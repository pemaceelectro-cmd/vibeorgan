#pragma once
// Lists in Session replies, in the Tcl list notation the Windows Studio exchanges with its
// Tcl/Tk interface: elements separated by spaces, braces around elements that contain spaces
// or braces, backslashes for anything else. Elements may themselves be lists.
#include <string>
#include <vector>

namespace studio {
std::string joinList(const std::vector<std::string>& items);
// Throws std::runtime_error on a malformed list.
std::vector<std::string> splitList(const std::string& text);
}
