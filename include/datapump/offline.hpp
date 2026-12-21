#pragma once

namespace datapump::offline {
// Native entry points call this before creating application threads or opening
// devices. Linux permits only local Unix IPC sockets and closes inherited IP
// sockets. An installation error prevents startup. Other platforms retain the
// source-level offline contract without claiming this Linux kernel boundary.
void enforce();
bool enforced();
}
