#pragma once

#include <string>
#include <vector>

namespace vpo::ui {
// One editable top-level member of a JSON object. Numbers, strings and lists of numbers are
// editable; other members are kept unchanged when the form is applied.
struct FormEntry {
    enum class Kind { Number, Text, NumberList };
    std::string key;
    std::string label;
    std::string text; // Lists are comma-separated.
    Kind kind = Kind::Number;
    bool readOnly = false; // Identifiers must match the instrument.
};

// element selects an object of a top-level array; -1 uses the document object itself.
// Throws std::invalid_argument when the document does not have the expected shape.
std::vector<FormEntry> formEntries(const std::string &document, int element = -1);
// Returns the document with the edited values. Throws std::invalid_argument naming the
// field when a value is not a finite number or a list of finite numbers.
std::string applyForm(const std::string &document, const std::vector<FormEntry> &entries,
                      int element = -1);
// Display names of the objects of a top-level array, from their "name" or "id".
std::vector<std::string> formElementNames(const std::string &document);
}
