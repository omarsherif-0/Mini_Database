#include "CommandParser.h"

#include "TextUtils.h"

#include <cmath>

using namespace std;

namespace {

bool isSymbolStart(char c) { return c == '=' || c == '<' || c == '>' || c == '!' || c == ',' || c == '"'; }

string describeToken(const string& text) { return text.empty() ? "the end of the command" : "'" + text + "'"; }

}  // namespace

// ----------------------------------------------------------------- tokenizer

vector<CommandParser::Token> CommandParser::tokenize(const string& line) {
    vector<Token> tokens;
    size_t i = 0;
    while (i < line.size()) {
        const char c = line[i];
        if (c == ' ' || c == '\t' || c == '\r' || c == '\n') {
            ++i;
            continue;
        }
        Token t;
        if (c == '"') {
            const size_t close = line.find('"', i + 1);
            if (close == string::npos) throw ParseError("a quoted value is missing its closing \"");
            t.kind = Token::String;
            t.text = line.substr(i + 1, close - i - 1);
            i = close + 1;
        } else if (c == '!' || c == '<' || c == '>') {
            t.kind = Token::Symbol;
            if (i + 1 < line.size() && line[i + 1] == '=') {
                t.text = string(1, c) + "=";
                i += 2;
            } else {
                if (c == '!') throw ParseError("'!' must be followed by '=' (not equal is written !=)");
                t.text = string(1, c);
                ++i;
            }
        } else if (c == '=' || c == ',') {
            t.kind = Token::Symbol;
            t.text = string(1, c);
            ++i;
        } else {
            t.kind = Token::Word;
            while (i < line.size() && line[i] != ' ' && line[i] != '\t' && line[i] != '\r' && !isSymbolStart(line[i])) {
                t.text += line[i++];
            }
        }
        tokens.push_back(t);
    }
    tokens.push_back(Token());  // End marker
    return tokens;
}

// -------------------------------------------------------------------- cursor

bool CommandParser::Cursor::peekKeyword(const char* keyword) const {
    return peek().kind == Token::Word && textutils::equalsIgnoreCase(peek().text, keyword);
}

bool CommandParser::Cursor::acceptKeyword(const char* keyword) {
    if (!peekKeyword(keyword)) return false;
    next();
    return true;
}

void CommandParser::Cursor::expectKeyword(const char* keyword, const string& context) {
    if (!acceptKeyword(keyword)) {
        throw ParseError(context + ": expected " + keyword + " but found " + describeToken(peek().text));
    }
}

bool CommandParser::Cursor::acceptSymbol(const char* symbol) {
    if (peek().kind != Token::Symbol || peek().text != symbol) return false;
    next();
    return true;
}

void CommandParser::Cursor::expectEnd(const string& context) const {
    if (!atEnd()) throw ParseError(context + ": unexpected " + describeToken(peek().text) + " at the end");
}

// ------------------------------------------------------------ small pieces

size_t CommandParser::parseField(Cursor& c, const string& context) const {
    const Token& t = c.next();
    if (t.kind != Token::Word) throw ParseError(context + ": expected a field name but found " + describeToken(t.text));
    size_t index = 0;
    if (!schema_.findField(t.text, index)) {
        throw ParseError(context + ": unknown field '" + t.text + "' (type FIELDS to list the fields)");
    }
    return index;
}

Value CommandParser::parseValue(Cursor& c, size_t field, const string& context) const {
    const Token& t = c.next();
    if (t.kind != Token::Word && t.kind != Token::String) {
        throw ParseError(context + ": expected a value for " + schema_.field(field).name + " but found " + describeToken(t.text));
    }
    Value v;
    string error;
    if (!Value::parse(t.text, schema_.field(field).type, v, error)) {
        throw ParseError(context + ": " + schema_.field(field).name + " expects " +
                         (schema_.field(field).type == FieldType::Number ? "a number" : "text") + " - " + error);
    }
    return v;
}

size_t CommandParser::parseCount(Cursor& c, size_t maxValue, const string& what) {
    const Token& t = c.next();
    if (t.kind != Token::Word || t.text.empty() || t.text.size() > 9) {
        throw ParseError("expected " + what + " (a whole number from 1 to " + to_string(maxValue) + ") but found " + describeToken(t.text));
    }
    for (char ch : t.text) {
        if (!textutils::isDigit(ch)) {
            throw ParseError("expected " + what + " (a whole number from 1 to " + to_string(maxValue) + ") but found " + describeToken(t.text));
        }
    }
    const size_t n = static_cast<size_t>(stoul(t.text));
    if (n < 1 || n > maxValue) throw ParseError(what + " must be from 1 to " + to_string(maxValue));
    return n;
}

long CommandParser::parseId(Cursor& c, const string& context) {
    const Token& t = c.next();
    Value v;
    string error;
    if (t.kind != Token::Word || !Value::parse(t.text, FieldType::Number, v, error) || v.asNumber() != floor(v.asNumber()) ||
        v.asNumber() < 1 || v.asNumber() > 2000000000.0) {
        throw ParseError(context + ": expected a record id (a positive whole number) but found " + describeToken(t.text));
    }
    return static_cast<long>(v.asNumber());
}

IndexKind CommandParser::parseIndexKind(Cursor& c, const string& context) {
    if (c.acceptKeyword("HASH")) return IndexKind::Hash;
    if (c.acceptKeyword("AVL")) return IndexKind::Avl;
    throw ParseError(context + ": expected HASH or AVL but found " + describeToken(c.peek().text));
}

string CommandParser::parseFileName(Cursor& c, const string& context) {
    const Token& t = c.next();
    if (t.kind != Token::Word && t.kind != Token::String) throw ParseError(context + ": expected a file name");
    if (t.text.empty()) throw ParseError(context + ": the file name is empty");
    return t.text;
}

void CommandParser::parseLimit(Cursor& c, Command& cmd) const {
    if (!c.acceptKeyword("LIMIT")) return;
    cmd.hasLimit = true;
    if (c.acceptKeyword("ALL")) {
        cmd.limit = 0;
        return;
    }
    cmd.limit = parseCount(c, kMaxLimit, "LIMIT");
}

// -------------------------------------------------------------- conditions

Condition CommandParser::parseCondition(Cursor& c) const {
    Condition cond;
    cond.field = parseField(c, "condition");
    const string fieldName = schema_.field(cond.field).name;
    const Token& op = c.peek();
    if (op.kind == Token::Symbol) {
        const string s = op.text;
        c.next();
        if (s == "=") cond.op = CompareOp::Equal;
        else if (s == "!=") cond.op = CompareOp::NotEqual;
        else if (s == "<") cond.op = CompareOp::Less;
        else if (s == "<=") cond.op = CompareOp::LessEqual;
        else if (s == ">") cond.op = CompareOp::Greater;
        else if (s == ">=") cond.op = CompareOp::GreaterEqual;
        else throw ParseError("condition on " + fieldName + ": '" + s + "' is not a comparison operator");
        cond.value = parseValue(c, cond.field, "condition on " + fieldName);
        return cond;
    }
    if (c.acceptKeyword("BETWEEN")) {
        cond.op = CompareOp::Between;
        cond.value = parseValue(c, cond.field, "BETWEEN on " + fieldName);
        c.expectKeyword("AND", "BETWEEN on " + fieldName);
        cond.value2 = parseValue(c, cond.field, "BETWEEN on " + fieldName);
        if (cond.value.compare(cond.value2) > 0) {
            throw ParseError("BETWEEN on " + fieldName + ": the low value " + cond.value.toString() +
                             " is greater than the high value " + cond.value2.toString());
        }
        return cond;
    }
    if (c.acceptKeyword("CONTAINS")) {
        if (schema_.field(cond.field).type != FieldType::Text) {
            throw ParseError("CONTAINS works on text fields only; " + fieldName + " is numeric");
        }
        cond.op = CompareOp::Contains;
        cond.value = parseValue(c, cond.field, "CONTAINS on " + fieldName);
        return cond;
    }
    throw ParseError("condition on " + fieldName + ": expected =, !=, <, <=, >, >=, BETWEEN or CONTAINS but found " +
                     describeToken(op.text));
}

ConditionList CommandParser::parseConditions(Cursor& c) const {
    ConditionList list;
    list.conditions.push_back(parseCondition(c));
    bool connectorSeen = false;
    while (c.peekKeyword("AND") || c.peekKeyword("OR")) {
        const Connector connector = c.peekKeyword("AND") ? Connector::And : Connector::Or;
        c.next();
        if (connectorSeen && connector != list.connector) {
            throw ParseError("use either AND or OR in one query, not both (there are no parentheses to group them)");
        }
        list.connector = connector;
        connectorSeen = true;
        list.conditions.push_back(parseCondition(c));
    }
    return list;
}

void CommandParser::parseAssignments(Cursor& c, Command& cmd, const string& context) const {
    while (!c.atEnd()) {
        const size_t field = parseField(c, context);
        if (!c.acceptSymbol("=")) {
            throw ParseError(context + ": expected '=' after " + schema_.field(field).name + " but found " + describeToken(c.peek().text));
        }
        const Value v = parseValue(c, field, context);
        for (const pair<size_t, Value>& existing : cmd.assignments) {
            if (existing.first == field) throw ParseError(context + ": " + schema_.field(field).name + " is given twice");
        }
        cmd.assignments.push_back(make_pair(field, v));
        c.acceptSymbol(",");  // commas between assignments are optional
    }
    if (cmd.assignments.empty()) throw ParseError(context + ": expected field=value pairs");
}

// ------------------------------------------------------------------- parse

Command CommandParser::parse(const string& rawLine) const {
    string line = textutils::trim(rawLine);
    while (!line.empty() && line.back() == ';') line = textutils::trim(line.substr(0, line.size() - 1));
    Command cmd;
    if (line.empty() || line[0] == '#' || line.compare(0, 2, "--") == 0) return cmd;  // blank or comment

    const vector<Token> tokens = tokenize(line);
    Cursor c(tokens);
    const Token& first = c.next();
    if (first.kind != Token::Word) throw ParseError("a command must start with a keyword such as FIND or HELP");
    const string keyword = textutils::toUpper(first.text);

    if (keyword == "HELP") {
        cmd.type = CommandType::Help;
        // Only the first word is the topic, so "HELP CREATE INDEX" also works.
        if (!c.atEnd()) cmd.text = textutils::toUpper(c.next().text);
    } else if (keyword == "FIELDS" || keyword == "SCHEMA") {
        cmd.type = CommandType::Fields;
        c.expectEnd(keyword);
    } else if (keyword == "SHOW") {
        cmd.type = CommandType::Show;
        cmd.id = parseId(c, "SHOW");
        c.expectEnd("SHOW");
    } else if (keyword == "LIST") {
        cmd.type = CommandType::List;
        parseLimit(c, cmd);
        c.expectEnd("LIST");
    } else if (keyword == "FIND") {
        cmd.type = CommandType::Find;
        if (c.atEnd()) throw ParseError("FIND needs at least one condition, e.g. FIND home = Liverpool");
        cmd.where = parseConditions(c);
        if (c.acceptKeyword("ORDER")) {
            c.expectKeyword("BY", "ORDER BY");
            cmd.hasOrder = true;
            cmd.orderField = parseField(c, "ORDER BY");
            if (c.acceptKeyword("DESC")) cmd.orderAscending = false;
            else c.acceptKeyword("ASC");
        }
        parseLimit(c, cmd);
        c.expectEnd("FIND");
    } else if (keyword == "SORT") {
        cmd.type = CommandType::Sort;
        c.acceptKeyword("BY");
        cmd.field = parseField(c, "SORT");
        if (c.acceptKeyword("DESC")) cmd.ascending = false;
        else c.acceptKeyword("ASC");
        parseLimit(c, cmd);
        c.expectEnd("SORT");
    } else if (keyword == "TOP" || keyword == "BOTTOM") {
        cmd.type = keyword == "TOP" ? CommandType::Top : CommandType::Bottom;
        cmd.k = parseCount(c, kMaxLimit, keyword + " k");
        c.acceptKeyword("BY");
        cmd.field = parseField(c, keyword);
        c.expectEnd(keyword);
    } else if (keyword == "MIN" || keyword == "MAX") {
        cmd.type = keyword == "MIN" ? CommandType::Min : CommandType::Max;
        cmd.field = parseField(c, keyword);
        c.expectEnd(keyword);
    } else if (keyword == "COUNT") {
        cmd.type = CommandType::Count;
        if (c.acceptKeyword("WHERE")) cmd.where = parseConditions(c);
        c.expectEnd("COUNT");
    } else if (keyword == "AVG") {
        cmd.type = CommandType::Avg;
        cmd.field = parseField(c, "AVG");
        if (schema_.field(cmd.field).type != FieldType::Number) {
            throw ParseError("AVG needs a numeric field; " + schema_.field(cmd.field).name + " is text");
        }
        if (c.acceptKeyword("WHERE")) cmd.where = parseConditions(c);
        c.expectEnd("AVG");
    } else if (keyword == "INSERT") {
        cmd.type = CommandType::Insert;
        parseAssignments(c, cmd, "INSERT");
    } else if (keyword == "UPDATE") {
        cmd.type = CommandType::Update;
        cmd.id = parseId(c, "UPDATE");
        c.expectKeyword("SET", "UPDATE");
        parseAssignments(c, cmd, "UPDATE");
    } else if (keyword == "DELETE") {
        cmd.type = CommandType::Delete;
        cmd.id = parseId(c, "DELETE");
        c.expectEnd("DELETE");
    } else if (keyword == "SAVE") {
        cmd.type = CommandType::Save;
        if (!c.atEnd()) cmd.text = parseFileName(c, "SAVE");
        c.expectEnd("SAVE");
    } else if (keyword == "CREATE" || keyword == "DROP") {
        cmd.type = keyword == "CREATE" ? CommandType::CreateIndex : CommandType::DropIndex;
        cmd.indexKind = parseIndexKind(c, keyword);
        c.expectKeyword("INDEX", keyword);
        c.expectKeyword("ON", keyword);
        cmd.field = parseField(c, keyword + " INDEX");
        c.expectEnd(keyword + " INDEX");
    } else if (keyword == "INDEXES") {
        cmd.type = CommandType::Indexes;
        c.expectEnd("INDEXES");
    } else if (keyword == "TREE") {
        cmd.type = CommandType::Tree;
        cmd.field = parseField(c, "TREE");
        c.expectEnd("TREE");
    } else if (keyword == "COLUMNS") {
        cmd.type = CommandType::Columns;
        if (c.acceptKeyword("ALL")) {
            cmd.allColumns = true;
        } else {
            while (!c.atEnd()) {
                cmd.columns.push_back(parseField(c, "COLUMNS"));
                c.acceptSymbol(",");
            }
            if (cmd.columns.empty()) throw ParseError("COLUMNS: list field names, or ALL");
        }
        c.expectEnd("COLUMNS");
    } else if (keyword == "RUN") {
        cmd.type = CommandType::Run;
        cmd.text = parseFileName(c, "RUN");
        c.expectEnd("RUN");
    } else if (keyword == "BENCHMARK") {
        cmd.type = CommandType::Benchmark;
        if (c.acceptKeyword("SORT")) {
            cmd.benchmarkSort = true;
            cmd.field = parseField(c, "BENCHMARK SORT");
        } else {
            if (c.atEnd()) throw ParseError("BENCHMARK needs a condition (e.g. home = Arsenal) or SORT <field>");
            cmd.where.conditions.push_back(parseCondition(c));
            const CompareOp op = cmd.where.conditions[0].op;
            if (op == CompareOp::NotEqual || op == CompareOp::Contains) {
                throw ParseError("BENCHMARK compares index methods; use =, <, <=, >, >= or BETWEEN");
            }
        }
        if (c.acceptKeyword("SCALE")) cmd.scale = parseCount(c, kMaxScale, "SCALE");
        c.expectEnd("BENCHMARK");
    } else if (keyword == "EXIT" || keyword == "QUIT") {
        cmd.type = CommandType::Exit;
        c.expectEnd(keyword);
    } else {
        throw ParseError("unknown command '" + first.text + "' (type HELP for the list of commands)");
    }
    return cmd;
}
