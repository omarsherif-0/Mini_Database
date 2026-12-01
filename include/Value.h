#ifndef MINIDB_VALUE_H
#define MINIDB_VALUE_H

#include <cstdint>
#include <string>
using namespace std;

enum class FieldType
{
    Number,
    Text
};

/*
 * Value — one field value of a record: either a number or a piece of text.
 *
 * Responsibilities: hold the value, compare two values (the order used by the
 * AVL index, range queries and sorting), test equality and compute a hash
 * (used by the hash index), parse user input for a given field type, and
 * format itself for display and for the data file.
 *
 * Design decisions
 *  - Numbers are stored as double so the same code handles whole numbers
 *    (goals, shots) and decimals; integral values are printed without ".0".
 *  - Text comparison and hashing ignore letter case, so FIND home = liverpool
 *    finds "Liverpool". The original spelling is kept for display. hash() and
 *    compare() agree: values that compare equal always hash equally.
 *  - A field never mixes types (the schema fixes each field's type), but
 *    compare() still defines numbers < text so the order is always total.
 */
class Value
{
public:
    Value();
    static Value number(double n);
    static Value text(const string &s);

    FieldType type() const { return type_; }
    bool isNumber() const { return type_ == FieldType::Number; }
    double asNumber() const { return number_; }
    const string &asText() const { return text_; }

    // Negative / zero / positive like strcmp.
    int compare(const Value &other) const;
    bool equals(const Value &other) const { return compare(other) == 0; }
    uint64_t hash() const;

    string toString() const;

    // Parses raw user/file text as a value of the given type. Text must be
    // non-empty and may not contain '|' (the data file separator).
    static bool parse(const string &raw, FieldType type, Value &out, string &error);

private:
    FieldType type_;
    double number_;
    string text_;
};

#endif
