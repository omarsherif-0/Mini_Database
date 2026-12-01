#include "CommandShell.h"

#include "Benchmark.h"
#include "Sorting.h"
#include "TextUtils.h"

#include <chrono>
#include <fstream>
#include <iostream>

using namespace std;

namespace {

/*
 * The query-language reference shown by HELP (F7). One entry per command:
 * its syntax, what it does and an example that works on our dataset.
 */
struct HelpEntry {
    const char* keyword;
    const char* syntax;
    const char* meaning;
    const char* example;
};

const HelpEntry kHelp[] = {
    {"HELP", "HELP [command]", "list every command, or explain one", "HELP FIND"},
    {"FIELDS", "FIELDS", "list the fields, their labels and types", "FIELDS"},
    {"SHOW", "SHOW <id>", "show one record (uses the primary hash index)", "SHOW 130"},
    {"LIST", "LIST [LIMIT n|ALL]", "list all records in file order", "LIST LIMIT 5"},
    {"FIND", "FIND <cond> [AND|OR <cond> ...] [ORDER BY <field> [ASC|DESC]] [LIMIT n|ALL]",
     "records matching conditions; <cond> is  <field> =|!=|<|<=|>|>= <value>,\n"
     "                     <field> BETWEEN <low> AND <high>,  or  <field> CONTAINS <text>.\n"
     "                     Use AND or OR (not both) in one query; quote text with spaces",
     "FIND home = \"Man City\" AND home_goals >= 3"},
    {"SORT", "SORT <field> [ASC|DESC] [LIMIT n|ALL]", "all records ordered by a field", "SORT home_shots DESC LIMIT 10"},
    {"TOP", "TOP <k> <field>", "the k records with the highest values", "TOP 5 home_goals"},
    {"BOTTOM", "BOTTOM <k> <field>", "the k records with the lowest values", "BOTTOM 3 home_shots"},
    {"MIN", "MIN <field>", "all records sharing the smallest value", "MIN away_shots"},
    {"MAX", "MAX <field>", "all records sharing the largest value", "MAX away_goals"},
    {"COUNT", "COUNT [WHERE <conditions>]", "how many records match", "COUNT WHERE result = D"},
    {"AVG", "AVG <numeric field> [WHERE <conditions>]", "count and average of a numeric field over matching records",
     "AVG home_goals WHERE home = Liverpool"},
    {"INSERT", "INSERT <field>=<value> [,] ...", "add a record; give every field (id is optional: next free id)",
     "INSERT date=2025-08-15 home=Liverpool away=Bournemouth home_goals=4 away_goals=2 result=H referee=\"A Taylor\" "
     "home_shots=19 away_shots=10 home_on_target=10 away_on_target=3 home_corners=6 away_corners=7"},
    {"UPDATE", "UPDATE <id> SET <field>=<value> [,] ...", "change fields of a record (not its id)",
     "UPDATE 381 SET home_goals=3, result=H"},
    {"DELETE", "DELETE <id>", "remove a record", "DELETE 381"},
    {"SAVE", "SAVE [file]", "write the dataset to its file, or to another file", "SAVE"},
    {"CREATE", "CREATE HASH|AVL INDEX ON <field>", "build an index while the program runs", "CREATE AVL INDEX ON home_goals"},
    {"DROP", "DROP HASH|AVL INDEX ON <field>", "remove an index", "DROP HASH INDEX ON home"},
    {"INDEXES", "INDEXES", "list every index with its statistics", "INDEXES"},
    {"TREE", "TREE <field>", "height, node count and drawing of the AVL index on a field", "TREE home_goals"},
    {"COLUMNS", "COLUMNS ALL | <field> [,] ...", "choose the columns shown in result tables", "COLUMNS id date home away home_goals away_goals"},
    {"RUN", "RUN <file>", "run every command in a text file", "RUN tests/sample_commands.txt"},
    {"BENCHMARK", "BENCHMARK <cond> [SCALE n]  |  BENCHMARK SORT <field> [SCALE n]",
     "time full scan vs HASH vs AVL for one query (SCALE copies the data n times, n <= 100)",
     "BENCHMARK home = Arsenal SCALE 50"},
    {"EXIT", "EXIT  (or QUIT)", "leave the program (asks to save unsaved changes)", "EXIT"},
};

typedef chrono::steady_clock Clock;

}  // namespace

CommandShell::CommandShell(Database& database, ostream& out)
    : db_(database), out_(out), engine_(database), parser_(database.schema()), printer_(database.schema(), out) {}

int CommandShell::runInteractive() {
    out_ << "\nType HELP for the list of commands, EXIT to quit.\n";
    string line;
    while (true) {
        out_ << "\nminidb> " << flush;
        if (!getline(cin, line)) {
            out_ << "\nInput ended.";
            if (db_.hasUnsavedChanges()) out_ << " Unsaved changes were NOT written to the file.";
            out_ << '\n';
            return 0;
        }
        if (!execute(line, 0)) return 0;
    }
}

bool CommandShell::runFile(const string& path, int depth) {
    if (depth > kMaxRunDepth) {
        out_ << "  Error: RUN files are nested more than " << kMaxRunDepth << " levels deep (does a file run itself?)\n";
        return false;
    }
    const string resolved = textutils::resolveProjectPath(path);
    ifstream in(resolved);
    if (!in) {
        out_ << "  Error: cannot open command file \"" << path << "\"\n";
        return false;
    }
    out_ << "--- running " << resolved << " ---\n";
    string line;
    size_t executed = 0;
    while (getline(in, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const string trimmed = textutils::trim(line);
        if (trimmed.empty()) continue;
        if (trimmed[0] == '#' || trimmed.compare(0, 2, "--") == 0) {
            out_ << '\n' << trimmed << '\n';  // comments explain what the next command shows
            continue;
        }
        out_ << "minidb> " << trimmed << '\n';
        ++executed;
        if (!execute(trimmed, depth + 1)) {
            out_ << "  (EXIT inside a command file only stops that file)\n";
            break;
        }
    }
    out_ << "--- finished " << resolved << ": " << executed << " command(s) ---\n";
    return true;
}

bool CommandShell::execute(const string& line, int depth) {
    Command cmd;
    try {
        cmd = parser_.parse(line);
    } catch (const ParseError& e) {
        out_ << "  Error: " << e.what() << '\n';
        return true;
    }
    bool keepGoing = true;
    try {
        dispatch(cmd, depth, keepGoing);
    } catch (const exception& e) {
        // Anything unexpected (e.g. out of memory on a huge SCALE) is reported
        // instead of terminating the program.
        out_ << "  Error: " << e.what() << '\n';
    }
    return keepGoing;
}

void CommandShell::dispatch(const Command& cmd, int depth, bool& keepGoing) {
    switch (cmd.type) {
        case CommandType::Empty: break;
        case CommandType::Help: doHelp(cmd.text); break;
        case CommandType::Fields: doFields(); break;
        case CommandType::Show: doShow(cmd.id); break;
        case CommandType::List: showResult(engine_.select(ConditionList()), cmd.hasLimit, cmd.limit); break;
        case CommandType::Find: doFind(cmd); break;
        case CommandType::Sort:
            showResult(engine_.sortedBy(cmd.field, cmd.ascending, cmd.hasLimit ? cmd.limit : 0), cmd.hasLimit, cmd.limit);
            break;
        case CommandType::Top:
        case CommandType::Bottom:
            showResult(engine_.top(cmd.field, cmd.k, cmd.type == CommandType::Top), true, 0);
            break;
        case CommandType::Min:
        case CommandType::Max: {
            const QueryResult r = engine_.extreme(cmd.field, cmd.type == CommandType::Max);
            if (!r.records.empty()) {
                out_ << "  " << (cmd.type == CommandType::Max ? "Largest " : "Smallest ") << db_.schema().field(cmd.field).name
                     << " = " << r.records[0]->get(cmd.field).toString() << " (" << r.records.size() << " record(s))\n";
            }
            showResult(r, false, 0);
            break;
        }
        case CommandType::Count:
        case CommandType::Avg: doCountOrAvg(cmd); break;
        case CommandType::Insert: doInsert(cmd); break;
        case CommandType::Update: doUpdate(cmd); break;
        case CommandType::Delete: doDelete(cmd.id); break;
        case CommandType::Save: doSave(cmd.text); break;
        case CommandType::CreateIndex: doCreateIndex(cmd); break;
        case CommandType::DropIndex: doDropIndex(cmd); break;
        case CommandType::Indexes: doIndexes(); break;
        case CommandType::Tree: doTree(cmd.field); break;
        case CommandType::Columns: doColumns(cmd); break;
        case CommandType::Run: runFile(cmd.text, depth); break;
        case CommandType::Benchmark: doBenchmark(cmd); break;
        case CommandType::Exit:
            if (depth > 0 || confirmExit()) keepGoing = false;
            break;
    }
}

void CommandShell::showResult(const QueryResult& result, bool hasLimit, size_t limit) {
    if (hasLimit && limit > 0 && result.records.size() > limit) {
        QueryResult limited = result;
        limited.records.resize(limit);
        printer_.printTable(limited.records, columns_, 0);
        printer_.printReport(limited, db_.recordCount());
        return;
    }
    printer_.printTable(result.records, columns_, hasLimit ? 0 : ResultPrinter::kDefaultDisplayRows);
    printer_.printReport(result, db_.recordCount());
}

void CommandShell::doHelp(const string& topic) const {
    if (!topic.empty()) {
        for (const HelpEntry& h : kHelp) {
            if (topic == h.keyword || (topic == "QUIT" && string(h.keyword) == "EXIT")) {
                out_ << "  " << h.syntax << "\n    " << h.meaning << "\n    example: " << h.example << '\n';
                return;
            }
        }
        out_ << "  No command called " << topic << ". Type HELP for the list.\n";
        return;
    }
    out_ << "Commands (keywords and field names are not case-sensitive; '#' or '--' starts a comment):\n";
    for (const HelpEntry& h : kHelp) {
        out_ << "\n  " << h.syntax << "\n      " << h.meaning << "\n      e.g. " << h.example << '\n';
    }
    out_ << "\nText values with spaces need double quotes: home = \"Man City\". Type FIELDS for the field names.\n";
}

void CommandShell::doFields() const {
    const Schema& s = db_.schema();
    Record* sample = nullptr;
    db_.forEachRecord([&](Record* r) {
        if (sample == nullptr) sample = r;
    });
    out_ << "  " << textutils::padRight("field", 22) << textutils::padRight("label", 9) << textutils::padRight("type", 7)
         << "example\n";
    for (size_t f = 0; f < s.size(); ++f) {
        out_ << "  " << textutils::padRight(s.field(f).name, 22) << textutils::padRight(s.field(f).label, 9)
             << textutils::padRight(s.field(f).type == FieldType::Number ? "num" : "text", 7)
             << (sample != nullptr ? sample->get(f).toString() : string()) << '\n';
    }
    out_ << "  (" << db_.recordCount() << " records; either the name or the label can be used in commands)\n";
}

void CommandShell::doShow(long id) {
    const QueryResult r = engine_.byId(id);
    if (r.records.empty()) {
        out_ << "  No record has id " << id << ".\n";
    } else {
        printer_.printRecord(*r.records[0]);
    }
    printer_.printReport(r, db_.recordCount());
}

void CommandShell::doFind(const Command& cmd) {
    QueryResult r = engine_.select(cmd.where);
    if (cmd.hasOrder) {
        const Clock::time_point start = Clock::now();
        RecordSorter::sortByField(r.records, cmd.orderField, cmd.orderAscending);
        r.microseconds += chrono::duration<double, micro>(Clock::now() - start).count();
        r.method += "; then merge sort by " + db_.schema().field(cmd.orderField).name;
    }
    showResult(r, cmd.hasLimit, cmd.limit);
}

void CommandShell::doCountOrAvg(const Command& cmd) {
    const QueryResult r = engine_.select(cmd.where);
    const string scope = cmd.where.empty() ? "all records" : cmd.where.describe(db_.schema());
    if (cmd.type == CommandType::Count) {
        out_ << "  Count (" << scope << "): " << r.records.size() << '\n';
    } else {
        double sum = 0.0;
        for (Record* rec : r.records) sum += rec->get(cmd.field).asNumber();
        out_ << "  Count (" << scope << "): " << r.records.size() << '\n';
        if (r.records.empty()) {
            out_ << "  Average " << db_.schema().field(cmd.field).name << ": undefined (no matching records)\n";
        } else {
            out_ << "  Average " << db_.schema().field(cmd.field).name << ": "
                 << textutils::formatFixed(sum / static_cast<double>(r.records.size()), 3) << "   (sum "
                 << Value::number(sum).toString() << ")\n";
        }
    }
    printer_.printReport(r, db_.recordCount());
}

void CommandShell::doInsert(const Command& cmd) {
    const Schema& s = db_.schema();
    vector<Value> values(s.size());
    vector<bool> given(s.size(), false);
    for (const pair<size_t, Value>& a : cmd.assignments) {
        values[a.first] = a.second;
        given[a.first] = true;
    }
    if (!given[Schema::kIdField]) {
        values[Schema::kIdField] = Value::number(static_cast<double>(db_.nextFreeId()));
        given[Schema::kIdField] = true;
    }
    string missing;
    for (size_t f = 0; f < s.size(); ++f) {
        if (!given[f]) missing += (missing.empty() ? "" : ", ") + s.field(f).name;
    }
    if (!missing.empty()) {
        out_ << "  Error: INSERT needs a value for every field; missing: " << missing << '\n';
        return;
    }
    string error;
    if (!db_.insertRecord(values, error)) {
        out_ << "  Error: " << error << '\n';
        return;
    }
    out_ << "  Inserted record id " << values[Schema::kIdField].toString() << "; all " << db_.indexes().size()
         << " index(es) updated. " << db_.recordCount() << " records now.\n";
}

void CommandShell::doUpdate(const Command& cmd) {
    string error;
    if (!db_.updateRecord(cmd.id, cmd.assignments, error)) {
        out_ << "  Error: " << error << '\n';
        return;
    }
    size_t affected = 0;
    for (const Index* index : db_.indexes()) {
        for (const pair<size_t, Value>& a : cmd.assignments) {
            if (index->fieldIndex() == a.first) ++affected;
        }
    }
    out_ << "  Updated record " << cmd.id << " (" << affected << " index(es) on the changed fields re-keyed):\n";
    printer_.printRecord(*db_.findById(cmd.id));
}

void CommandShell::doDelete(long id) {
    string error;
    if (!db_.deleteRecord(id, error)) {
        out_ << "  Error: " << error << '\n';
        return;
    }
    out_ << "  Deleted record " << id << " from the table and from all " << db_.indexes().size() << " index(es). "
         << db_.recordCount() << " records left.\n";
}

void CommandShell::doSave(const string& file) {
    string message;
    if (db_.save(file, message)) {
        out_ << "  " << message << ".\n";
    } else {
        out_ << "  Error: " << message << ".\n";
    }
}

void CommandShell::doCreateIndex(const Command& cmd) {
    const Clock::time_point start = Clock::now();
    string error;
    if (!db_.createIndex(cmd.indexKind, cmd.field, error)) {
        out_ << "  Error: " << error << '\n';
        return;
    }
    const double ms = chrono::duration<double, milli>(Clock::now() - start).count();
    const Index* index = db_.indexOn(cmd.field, cmd.indexKind);
    out_ << "  Created " << index->kindName() << " index on " << index->fieldName() << ": " << index->entryCount()
         << " records, " << index->distinctKeyCount() << " distinct values, built in "
         << textutils::formatFixed(ms, 3) << " ms. Indexes now: " << db_.indexes().size() << ".\n";
}

void CommandShell::doDropIndex(const Command& cmd) {
    string error;
    if (!db_.dropIndex(cmd.indexKind, cmd.field, error)) {
        out_ << "  Error: " << error << '\n';
        return;
    }
    out_ << "  Dropped " << indexKindName(cmd.indexKind) << " index on " << db_.schema().field(cmd.field).name
         << ". Indexes now: " << db_.indexes().size() << ".\n";
}

void CommandShell::doIndexes() const {
    const vector<const Index*> list = db_.indexes();
    out_ << "  " << list.size() << " index(es):\n";
    for (size_t i = 0; i < list.size(); ++i) {
        out_ << "  " << (i + 1) << ". " << list[i]->kindName() << " index on " << list[i]->fieldName()
             << (db_.isPrimary(list[i]) ? "  (primary key, always present)" : "") << '\n';
        for (const string& line : list[i]->statistics()) out_ << "       " << line << '\n';
    }
}

void CommandShell::doTree(size_t field) const {
    const Index* index = db_.indexOn(field, IndexKind::Avl);
    const string name = db_.schema().field(field).name;
    if (index == nullptr) {
        out_ << "  There is no AVL index on " << name << ". Create one with: CREATE AVL INDEX ON " << name << '\n';
        return;
    }
    out_ << "  AVL index on " << name << ":\n";
    for (const string& line : index->statistics()) out_ << "    " << line << '\n';
    out_ << "  Structure (sideways: root at the left, larger keys above, [n] = records with that key):\n";
    const string drawing = index->structure(40);
    size_t start = 0;
    while (start < drawing.size()) {
        const size_t end = drawing.find('\n', start);
        out_ << "    " << drawing.substr(start, end - start) << '\n';
        if (end == string::npos) break;
        start = end + 1;
    }
}

void CommandShell::doColumns(const Command& cmd) {
    if (cmd.allColumns) {
        columns_.clear();
        out_ << "  Result tables now show all " << db_.schema().size() << " fields.\n";
        return;
    }
    columns_ = cmd.columns;
    out_ << "  Result tables now show:";
    for (size_t f : columns_) out_ << ' ' << db_.schema().field(f).name;
    out_ << '\n';
}

void CommandShell::doBenchmark(const Command& cmd) const {
    Benchmark bench(db_, out_);
    if (cmd.benchmarkSort) {
        bench.runSort(cmd.field, cmd.scale);
    } else {
        bench.runCondition(cmd.where.conditions[0], cmd.scale);
    }
}

bool CommandShell::confirmExit() {
    if (!db_.hasUnsavedChanges()) return true;
    for (int attempt = 0; attempt < 5; ++attempt) {
        out_ << "  There are unsaved changes. Save them before exiting? (y/n): " << flush;
        string answer;
        if (!getline(cin, answer)) {
            out_ << "\n  Input ended; changes NOT saved.\n";
            return true;
        }
        answer = textutils::toLower(textutils::trim(answer));
        if (answer == "n" || answer == "no") return true;
        if (answer == "y" || answer == "yes") {
            string message;
            if (db_.save("", message)) {
                out_ << "  " << message << ".\n";
                return true;
            }
            out_ << "  Error: " << message << ". Staying in the program so nothing is lost.\n";
            return false;
        }
    }
    out_ << "  No valid answer; staying in the program.\n";
    return false;
}
