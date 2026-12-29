#pragma once
#include <stdint.h>
#include <string>
#include <vector>

namespace trun {
    // Note: Thes functions are snake-case for historical reasons (this file, in various shapes and forms, exists in many of my projects)

    std::string& ltrim(std::string& str, const std::string& chars = "\t\n\v\f\r ");
    std::string& rtrim(std::string& str, const std::string& chars = "\t\n\v\f\r ");
    std::string& trim(std::string& str, const std::string& chars = "\t\n\v\f\r ");
    std::string &to_lower(std::string &str);
    std::string &to_upper(std::string &str);
    void split(std::vector<std::string> &strings, const char *strInput, int splitChar);

    bool match(const std::string &string, const std::string &pattern);
    bool match(const char *string, const char *pattern);

    // Does the name pass the filter, an -m / -t argument list?
    bool caseMatch(const std::string &caseName, const std::vector<std::string> &caseList);
    // Does the name match this single entry, which isn't an exclusion
    bool caseMatchEntry(const std::string &caseName, const std::string &entry);

    // Selects the items passing the filter, in the order they are to be executed: entry by entry ("b,-" is 'b' and then
    // the others). Items matching the same entry keep their order.
    template<typename TItem, typename TNameOf>
    std::vector<TItem> caseSelect(const std::vector<TItem> &items, TNameOf nameOf, const std::vector<std::string> &caseList) {
        std::vector<TItem> remaining;
        for (const auto &item : items) {
            if (caseMatch(nameOf(item), caseList)) {
                remaining.push_back(item);
            }
        }

        std::vector<TItem> selected;
        for (const auto &entry : caseList) {
            std::vector<TItem> notMatching;
            for (const auto &item : remaining) {
                const bool isMatch = (entry[0] != '!') && caseMatchEntry(nameOf(item), entry);
                (isMatch ? selected : notMatching).push_back(item);
            }
            remaining = notMatching;
        }
        // Just exclusions, there is no entry for the rest
        selected.insert(selected.end(), remaining.begin(), remaining.end());
        return selected;
    }

    uint32_t hex2dec(const char *s);
    uint32_t hex2dec(const std::string &str);


    int32_t to_int32(const std::string &str);
    int32_t to_int32(const char *str);
}
