#pragma once
#if defined(__linux__)
#include <linux/filter.h>
#include <vector>
namespace datapump::offline {
// Interpreted by the focused test without opening network connections.
std::vector<sock_filter> native_filter();
}
#endif
