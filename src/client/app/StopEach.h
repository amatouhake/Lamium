#pragma once
#include <exception>

namespace lamium {
// Stops the rows from last to first. A stop that throws is reported and the
// rows before it still stop: one failed cleanup must not leave the others
// installed (AGENTS.md rule 3). Every stop is idempotent and legal without a
// start, since a row skipped at start is stopped too (L-480).
template <class It, class Stop, class Report>
void stopEach(It first, It last, Stop stop, Report report) noexcept {
    while (last != first) {
        --last;
        try {
            stop(*last);
        } catch (std::exception const& error) {
            try { report(*last, error.what()); } catch (...) {}
        } catch (...) {
            try { report(*last, "unknown error"); } catch (...) {}
        }
    }
}
}
