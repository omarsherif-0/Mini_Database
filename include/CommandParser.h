#ifndef MINIDB_COMMAND_PARSER_H
#define MINIDB_COMMAND_PARSER_H

#include "Index.h"
#include "Query.h"
#include "Schema.h"

#include <stdexcept>
#include <string>
#include <utility>
#include <vector>
using namespace std;

enum class CommandType
{
    Empty,
    Help,
    Fields,
    Show,
    List,
    Find,
    Sort,
    Top,
    Bottom,
    Min,
    Max,
    Count,
    Avg,
    Insert,
    Update,
    Delete,
    Save,
    CreateIndex,
    DropIndex,
    Indexes,
    Tree,
    Columns,
    Run,
    Benchmark,
    Exit
};

/*
 * Command — one parsed command of our query language (F7), with every
 * argument already checked and converted to the right type. Only the members
 * that belong to the command's type are meaningful.
 */
struct Command
{
    CommandType type = CommandType::Empty;
    string text;           // HELP topic, SAVE / RUN file name
    long id = 0;           // SHOW, UPDATE, DELETE
    size_t field = 0;      // SORT, TOP, BOTTOM, MIN, MAX, AVG, TREE, index commands
    bool ascending = true; // SORT
    bool hasLimit = false; // LIMIT n / LIMIT ALL given
    size_t limit = 0;      // 0 with hasLimit = LIMIT ALL
    size_t k = 0;          // TOP / BOTTOM
    ConditionList where;   // FIND, COUNT, AVG, BENCHMARK
    bool hasOrder = false; // FIND ... ORDER BY
    size_t orderField = 0;
    bool orderAscending = true;
    vector<pair<size_t, Value>> assignments; // INSERT, UPDATE
    IndexKind indexKind = IndexKind::Hash;
    bool allColumns = false; // COLUMNS
    vector<size_t> columns;
    bool benchmarkSort = false; // BENCHMARK SORT <field>
    size_t scale = 1;           // BENCHMARK ... SCALE n
};

/*
 * ParseError — a clear, user-facing message about an invalid command.
 */
class ParseError : public runtime_error
{
public:
    explicit ParseError(const string &message) : runtime_error(message) {}
};

/*
 * CommandParser — turns one line of text into a Command (F7).
 *
 * Two steps: a tokenizer splits the line into words, "quoted strings" and the
 * symbols = != < <= > >= and the comma; then a recursive-descent parser reads
 * the tokens according to the grammar listed by HELP. Field names and values
 * are checked against the Schema while parsing, so every error is reported
 * before anything is executed, with a message saying what was expected.
 * Keywords and field names are case-insensitive.
 */
class CommandParser
{
public:
    explicit CommandParser(const Schema &schema) : schema_(schema) {}
    Command parse(const string &line) const; // throws ParseError

    static const size_t kMaxLimit = 1000000;
    static const size_t kMaxScale = 100;

private:
    struct Token
    {
        enum Kind
        {
            Word,
            String,
            Symbol,
            End
        } kind = End;
        string text;
    };

    // Reading position in the token list, with the small helpers the
    // recursive-descent functions need.
    class Cursor
    {
    public:
        explicit Cursor(const vector<Token> &tokens) : tokens_(tokens) {}
        const Token &peek() const { return tokens_[position_]; }
        const Token &next() { return tokens_[position_ < tokens_.size() - 1 ? position_++ : position_]; }
        bool atEnd() const { return peek().kind == Token::End; }
        bool peekKeyword(const char *keyword) const;
        bool acceptKeyword(const char *keyword);
        void expectKeyword(const char *keyword, const string &context);
        bool acceptSymbol(const char *symbol);
        void expectEnd(const string &context) const;

    private:
        const vector<Token> &tokens_;
        size_t position_ = 0;
    };

    const Schema &schema_;

    static vector<Token> tokenize(const string &line);

    size_t parseField(Cursor &c, const string &context) const;
    Value parseValue(Cursor &c, size_t field, const string &context) const;
    ConditionList parseConditions(Cursor &c) const;
    Condition parseCondition(Cursor &c) const;
    void parseAssignments(Cursor &c, Command &cmd, const string &context) const;
    void parseLimit(Cursor &c, Command &cmd) const;
    static size_t parseCount(Cursor &c, size_t maxValue, const string &what);
    static long parseId(Cursor &c, const string &context);
    static IndexKind parseIndexKind(Cursor &c, const string &context);
    static string parseFileName(Cursor &c, const string &context);
};

#endif
