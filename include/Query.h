#ifndef MINIDB_QUERY_H
#define MINIDB_QUERY_H

#include "Index.h"
#include "Record.h"
#include "Schema.h"
#include "Value.h"

#include <string>
#include <vector>
using namespace std;

enum class CompareOp
{
    Equal,
    NotEqual,
    Less,
    LessEqual,
    Greater,
    GreaterEqual,
    Between,
    Contains
};

/*
 * Condition — one test on one field, e.g. home_goals >= 3 or
 * date BETWEEN 2024-12-01 AND 2024-12-31 (F7).
 */
struct Condition
{
    size_t field = 0;
    CompareOp op = CompareOp::Equal;
    Value value;  // the compared value (the low end for BETWEEN)
    Value value2; // the high end for BETWEEN

    bool matches(const Record &record) const;
    bool isRangeOp() const;
    // Converts <, <=, >, >=, BETWEEN into a Range for the AVL index.
    Range toRange() const;
    string describe(const Schema &schema) const;
};

enum class Connector
{
    And,
    Or
};

/*
 * ConditionList — the conditions of one query joined by a single connector.
 * Mixing AND and OR in one query is rejected by the parser, so no operator
 * precedence or parentheses are needed and every query has one clear meaning.
 */
struct ConditionList
{
    vector<Condition> conditions;
    Connector connector = Connector::And;

    bool empty() const { return conditions.empty(); }
    bool matches(const Record &record) const;
    string describe(const Schema &schema) const;
};

/*
 * QueryResult — the records a query produced plus the statistics we report
 * after every query (F6): which method was used, how many records had to be
 * examined, and how long it took.
 */
struct QueryResult
{
    vector<Record *> records;
    string method; // human-readable plan
    bool usedIndex = false;
    size_t examined = 0; // records read to produce the answer
    double microseconds = 0.0;
};

#endif
