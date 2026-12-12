#include "app/StopEach.h"
#include <stdexcept>
#include <string>
#include <vector>
void check(bool, char const*);
void stopEachTests() {
    std::vector<int> rows{0, 1, 2, 3};
    std::vector<int> stopped;
    std::vector<std::string> reports;
    lamium::stopEach(rows.begin(), rows.end(),
        [&](int row) {
            stopped.push_back(row);
            if (row == 2) throw std::runtime_error("join failed");
            if (row == 1) throw 7;
        },
        [&](int row, char const* reason) { reports.push_back(std::to_string(row) + ":" + reason); });
    check(stopped == std::vector<int>{3, 2, 1, 0}, "every row stops, last first, even after throwing stops");
    check(reports == std::vector<std::string>{"2:join failed", "1:unknown error"}, "each failed stop is reported with its reason");

    stopped.clear();
    lamium::stopEach(rows.begin(), rows.begin() + 2, [&](int row) { stopped.push_back(row); },
        [](int, char const*) { throw std::runtime_error("logger down"); });
    check(stopped == std::vector<int>{1, 0}, "a rollback stops only the rows up to the failed one");

    stopped.clear();
    lamium::stopEach(rows.begin(), rows.end(), [&](int row) { stopped.push_back(row); if (row == 3) throw 1; },
        [](int, char const*) { throw std::runtime_error("logger down"); });
    check(stopped.size() == 4, "a failing report does not stop the rest");
}
