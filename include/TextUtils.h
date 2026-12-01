#ifndef MINIDB_TEXT_UTILS_H
#define MINIDB_TEXT_UTILS_H

#include <string>
#include <vector>
using namespace std;

/*
 * textutils — small string helpers used across the program (trimming, case
 * folding, splitting, padding, locating project files). ASCII-only on purpose:
 * the <cctype> functions are undefined for the negative char values found in
 * UTF-8 input, and the program must never crash on unusual input.
 */
namespace textutils
{

    string trim(const string &text);
    string toLower(const string &text);
    string toUpper(const string &text);
    bool isIdentifierChar(char c); // a-z A-Z 0-9 _
    bool isDigit(char c);
    vector<string> split(const string &text, char separator);
    bool equalsIgnoreCase(const string &a, const string &b);
    string padRight(const string &text, size_t width);
    string padLeft(const string &text, size_t width);
    string formatFixed(double value, int decimals);

    bool fileExists(const string &path);
    // Data files are named relative to the project folder; the program may run
    // from the project folder or a build folder below it, so path, ../path and
    // ../../path are tried in that order.
    string resolveProjectPath(const string &path);

} // namespace textutils

#endif
