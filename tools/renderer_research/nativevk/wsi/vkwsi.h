// Native Vulkan Win32 WSI lifecycle (diagnostic).
//
// vkwsi::Presenter owns the surface, swapchain, per-frame sync objects and command
// buffers for ONE HWND. It borrows an existing instance/device/queue, so a game can
// hand it its own handles. It never creates windows and never pumps messages.
#pragma once
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef VK_USE_PLATFORM_WIN32_KHR
#define VK_USE_PLATFORM_WIN32_KHR
#endif
#include <windows.h>

#include <vulkan/vulkan.h>

#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

namespace vkwsi {

// Outcome of a present or begin call. Fatal values latch the presenter until destroy.
enum class Status {
  Ok,          // frame acquired / presented
  Suboptimal,  // presented, swapchain will be recreated on the next beginFrame
  OutOfDate,   // present rejected, frame dropped, swapchain will be recreated
  Minimized,   // nothing acquired (window iconic or zero-sized); not an error
  NotReady,    // acquire or fence wait timed out; retry
  WindowLost,  // HWND destroyed or surface lost; fatal, latched
  Error,       // any other Vulkan failure; fatal, latched
  ExtentChanged,  // nothing acquired: the swapchain is not the size the caller expected
};

// Names a Status for logs. Never fails.
const char *toString(Status s);

// Call outcome. vk/where name the failing Vulkan step; fatal() latches the presenter.
struct Result {
  Status status = Status::Ok;
  VkResult vk = VK_SUCCESS;     // the failing Vulkan call result, if any
  const char *where = "";       // static string naming the failing step
  bool fatal() const { return status == Status::WindowLost || status == Status::Error; }
};

// Lifetime counters for frames, swapchains, skips and injected faults.
struct Stats {
  uint64_t framesBegun = 0, framesPresented = 0;
  uint64_t acquireCalls = 0, acquireOutOfDate = 0, acquireSuboptimal = 0;
  uint64_t presentOutOfDate = 0, presentSuboptimal = 0;
  uint64_t extentRecreate = 0, requestedRecreate = 0;
  uint64_t minimizedSkips = 0, notReady = 0;
  uint64_t swapchainsCreated = 0, swapchainsDestroyed = 0;
  uint64_t injectedAcquireOutOfDate = 0, injectedPresentOutOfDate = 0;
};

// Borrowed handles and limits for create(). The caller keeps owning every handle.
struct CreateInfo {
  VkInstance instance = VK_NULL_HANDLE;
  VkPhysicalDevice physical = VK_NULL_HANDLE;
  VkDevice device = VK_NULL_HANDLE;   // needs dynamicRendering + synchronization2 + VK_KHR_swapchain
  VkQueue queue = VK_NULL_HANDLE;     // graphics queue that can present to the surface
  uint32_t queueFamily = 0;
  HWND hwnd = nullptr;
  HINSTANCE hinstance = nullptr;      // default: GetModuleHandle(nullptr)
  uint32_t framesInFlight = 2;        // 1..4
  uint32_t minImageCount = 3;
  bool readback = false;
  VkPresentModeKHR presentMode = VK_PRESENT_MODE_FIFO_KHR;  // falls back to FIFO if unsupported
  uint64_t timeoutNs = 2'000'000'000ull;                    // fence wait / acquire timeout
  std::mutex *queueMutex = nullptr;   // optional: serializes this queue with the host application
  std::function<void(const std::string &)> log;             // optional
};

// One recording slot. Valid between beginFrame() and endFrame().
// beginFrame has already begun `cmd` and moved `image` UNDEFINED -> COLOR_ATTACHMENT_OPTIMAL
// (previous contents are discarded). Record rendering to `view`; leave the image in
// COLOR_ATTACHMENT_OPTIMAL. endFrame moves it to PRESENT_SRC_KHR and submits.
struct Frame {
  VkCommandBuffer cmd = VK_NULL_HANDLE;
  VkImage image = VK_NULL_HANDLE;
  VkImageView view = VK_NULL_HANDLE;
  VkExtent2D extent{};
  VkFormat format = VK_FORMAT_UNDEFINED;
  uint32_t imageIndex = 0;
  uint32_t slot = 0;
  uint64_t serial = 0;
};

// Which driver call the test hook reports as out-of-date without calling the driver.
enum class Inject { Acquire, Present };

// One-window swapchain owner. Borrows the device/queue; serializes queue use via queueMutex.
class Presenter {
public:
  // Leaves the object empty; create() does the work.
  Presenter() = default;
  // Tears down via destroy(); the borrowed device must still be valid.
  ~Presenter() { destroy(); }
  // A presenter owns one HWND lifetime; handles never transfer.
  Presenter(const Presenter &) = delete;
  Presenter &operator=(const Presenter &) = delete;

  // A minimized window at creation is accepted: the swapchain is built on first beginFrame.
  Result create(const CreateInfo &ci);
  // Idempotent. Waits for the device to go idle, then destroys everything incl. the surface.
  // Call before destroying the HWND is NOT required (the surface may outlive the window),
  // but the device must still be valid.
  void destroy();

  // Acquires an image and begins its command buffer. Waits on the slot fence first.
  // With expected, a swapchain of another size is not acquired from (ExtentChanged).
  Result beginFrame(Frame &out, const VkExtent2D *expected = nullptr);
  // Ends the command buffer, submits it and presents. The slot stays GPU-owned till its fence.
  Result endFrame(const Frame &frame);

  // Forces a swapchain rebuild on the next beginFrame.
  void requestRecreate() { needsRecreate_ = true; ++stats_.requestedRecreate; }
  // Test hook: the next acquire/present is reported as VK_ERROR_OUT_OF_DATE_KHR
  // without calling the driver.
  void injectOutOfDate(Inject where) { (where == Inject::Acquire ? injectAcquire_ : injectPresent_) = true; }

  // True once create() succeeds and before destroy() runs.
  bool created() const { return device_ != VK_NULL_HANDLE; }
  // True once a fatal Status latches; only destroy() clears it.
  bool failed() const { return failed_; }
  // The latched fatal result; valid only when failed() is true.
  const Result &failure() const { return failure_; }
  // Human-readable text of the last failure; empty when healthy.
  const std::string &lastError() const { return lastError_; }
  // Lifetime counters; safe to read any time.
  const Stats &stats() const { return stats_; }
  // Current swapchain extent and format.
  VkExtent2D extent() const { return cur_.extent; }
  VkFormat format() const { return cur_.format; }
  // Active present mode; falls back to FIFO when the request is unsupported.
  VkPresentModeKHR presentMode() const { return mode_; }
  // Image count of the current swapchain; 0 when none exists yet.
  uint32_t imageCount() const { return static_cast<uint32_t>(cur_.images.size()); }
  // In-flight frame slot count chosen at create(); 1..4.
  uint32_t framesInFlight() const { return frames_; }
  // Current swapchain (0/1) + retired swapchains not yet destroyed.
  uint32_t liveSwapchains() const { return (cur_.handle ? 1u : 0u) + static_cast<uint32_t>(retired_.size()); }
  // Retired swapchains still waiting for queued presents to drain.
  uint32_t retiredSwapchains() const { return static_cast<uint32_t>(retired_.size()); }
  // The borrowed window; null only before create() and after destroy().
  HWND hwnd() const { return hwnd_; }

private:
  // One swapchain with its images, views and per-image present semaphores.
  struct SwapchainRes {
    VkSwapchainKHR handle = VK_NULL_HANDLE;
    std::vector<VkImage> images;
    std::vector<VkImageView> views;
    std::vector<VkSemaphore> renderDone;  // one per image: reused only after re-acquire
    VkExtent2D extent{};
    VkFormat format = VK_FORMAT_UNDEFINED;
    uint32_t presentsSinceRetire = 0;
  };
  // One in-flight frame: fence plus acquire semaphore plus command buffer.
  struct Slot {
    VkFence fence = VK_NULL_HANDLE;
    VkSemaphore acquire = VK_NULL_HANDLE;
    VkCommandBuffer cmd = VK_NULL_HANDLE;
  };

  // Builds a Result, logs it unless it is a routine Minimized/NotReady.
  Result make(Status s, VkResult vk, const char *where, const std::string &detail);
  // Builds a Result and latches it as the presenter failure.
  Result fatal(Status s, VkResult vk, const char *where, const std::string &detail);
  // Maps a Vulkan error to WindowLost or Error and latches it.
  Result fatalVk(VkResult vk, const char *where);
  // Forwards a message to the optional create-time log callback.
  void say(const std::string &s) const { if (log_) log_(s); }
  // Builds the swapchain for the current surface size; Minimized when size is zero.
  Result createSwapchain();
  // Destroys one swapchain with its views and semaphores.
  void destroyResources(SwapchainRes &r);
  // Destroys retired swapchains once their presents drained; force skips the wait count.
  void collectRetired(bool force);
  // Holds the shared queue mutex when the host application shares this queue.
  std::unique_lock<std::mutex> lockQueue() const;

  VkInstance instance_ = VK_NULL_HANDLE;
  VkPhysicalDevice physical_ = VK_NULL_HANDLE;
  VkDevice device_ = VK_NULL_HANDLE;
  VkQueue queue_ = VK_NULL_HANDLE;
  uint32_t family_ = 0;
  HWND hwnd_ = nullptr;
  VkSurfaceKHR surface_ = VK_NULL_HANDLE;
  VkCommandPool pool_ = VK_NULL_HANDLE;
  std::vector<Slot> slots_;
  SwapchainRes cur_;
  std::vector<SwapchainRes> retired_;
  bool readback_ = false;
  VkPresentModeKHR wantedMode_ = VK_PRESENT_MODE_FIFO_KHR, mode_ = VK_PRESENT_MODE_FIFO_KHR;
  uint32_t frames_ = 2, minImages_ = 3;
  uint64_t timeoutNs_ = 2'000'000'000ull;
  std::mutex *queueMutex_ = nullptr;
  std::function<void(const std::string &)> log_;

  bool needsRecreate_ = false, frameOpen_ = false, failed_ = false;
  bool injectAcquire_ = false, injectPresent_ = false;
  uint64_t serial_ = 0;
  Result failure_;
  std::string lastError_;
  Stats stats_;
};

}  // namespace vkwsi
