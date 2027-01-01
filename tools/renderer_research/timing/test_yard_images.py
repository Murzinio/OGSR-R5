# Tests for timing/yard_images.py: identical RGBA8 buffers pass, changed/short/flat buffers fail.
import unittest
from yard_images import sample


# Back-buffer comparison checks of yard_images.sample.
class TestImages(unittest.TestCase):
    # Identical 8x8 buffers sample to 64 words; a flipped byte, short or flat buffer fails.
    def test_exact_and_faults(self):
        image = bytes(range(256))
        self.assertEqual(len(sample(image,image,8,8)),64)
        for a,b in [(image, image[:-1]+bytes([0])), (image[:-1], image[:-1]), (bytes(256),bytes(256))]:
            with self.assertRaises(ValueError):
                sample(a,b,8,8)
