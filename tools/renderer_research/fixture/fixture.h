#pragma once
#include <iosfwd>
#include <string>
#include <vector>

namespace renderer_fixture {
// Tokens and records remain ordered and are independent of graphics API handles.
struct Record { std::string kind; std::vector<std::string> fields; };
// A whole fixture as its ordered records.
struct Fixture { std::vector<Record> records; };
// Read and validate one fixture; throws on any malformed record.
Fixture read(std::istream& input);
// Validate record order, counts, references and draw ranges; throws.
void validate(const Fixture& fixture);
// Validate, then write the fixture back in canonical text form.
void write(std::ostream& output, const Fixture& fixture);
}
