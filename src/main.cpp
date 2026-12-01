/*
 * =============================================================================
 *  Assignment 3: Build Your Own Mini Database
 *  (Indexing with Hash Tables and AVL Trees)
 * =============================================================================
 *  Team: [Omar Gadallah - 900243262], [Nasser Hagras - 900241414], [Ahmad Fahim - 900221419]
 *
 *  1. DATASET (F1)
 *  All 380 matches of the Premier League 2024/25 season, 14 fields, in
 *  data/dataset.txt:
 *    id (num, unique 1..380) | date (text, YYYY-MM-DD) | home, away (text)
 *    home_goals, away_goals (num) | result (text: H/D/A) | referee (text)
 *    home_shots, away_shots, home_on_target, away_on_target,
 *    home_corners, away_corners (num)
 *  Source: football-data.co.uk 2024/25 results and match statistics, via
 *  DataHub (https://datahub.io/core/english-premier-league, season-2425.csv).
 *  Method: read with an AI web tool, 13 columns kept (betting odds dropped),
 *  ids added in chronological order. Verified by rebuilding the final league
 *  table and matching it for all 20 clubs against RSSSF
 *  (https://rsssf.org/tablese/eng2025.html); also 19 home + 19 away games per
 *  club, 1115 goals in total, and 10 random rows re-fetched and matched.
 *
 *  2. OVERVIEW
 *  main() loads the file into a Database and starts a CommandShell.
 *    CommandShell -> CommandParser (text -> Command)
 *                 -> QueryEngine   (chooses an index or a full scan)
 *                 -> ResultPrinter (tables + "method used" line)
 *  Database owns the Records and the Indexes (held only as Index*); a primary
 *  HASH index on id always exists. RecordSorter is our merge sort. Benchmark
 *  (F9) times full scan vs HASH vs AVL.
 *
 *                 +------------------------------------------+
 *                 |          Index  (abstract class)         |
 *                 |  supports(capability), insert, remove    |
 *                 |  findEqual, countEqual                   |
 *                 |  findRange                    [Range]    |
 *                 |  sorted, minimum, maximum, topK [Ordered]|
 *                 |  statistics, structure                   |
 *                 +------------------------------------------+
 *                       ^                             ^
 *       +-------------------------------+  +-------------------------------+
 *       | HashIndex: ExactMatch only    |  | AvlIndex: every capability    |
 *       | HashTable (chaining, grows)   |  | AvlTree (self-balancing)      |
 *       +-------------------------------+  +-------------------------------+
 *
 *  Unsupported operations: each index declares what it can do with
 *  supports(); the planner checks first and otherwise does a full scan. We
 *  did not let the hash index fake range queries by scanning, because that
 *  hides an O(n) cost and the "method used" report would be wrong.
 *  Duplicates: one hash node / AVL node per distinct value, holding the list
 *  of all records with that value.
 *
 *  3. FEATURE MAP
 *  F1 Dataset         Database::load, Schema::parseHeader
 *  F2 Records         Database::insertRecord / updateRecord / deleteRecord / save
 *  F3 Index ADT       Index (include/Index.h), createIndex()
 *  F4 Hash index      HashIndex + HashTable (include/HashTable.h), Value::hash
 *  F5 AVL index       AvlIndex + AvlTree (rotations, rebalance, range, top-k, draw)
 *  F6 Index mgmt      Database::createIndex / dropIndex / addToIndexes /
 *                     removeFromIndexes; index choice in QueryEngine
 *  F7 Query language  CommandParser, Query.cpp, CommandShell (HELP, RUN)
 *  F8 Interface       CommandShell::runInteractive, ResultPrinter
 *  F9 Measurements    Benchmark (BENCHMARK command), analysis in section 5
 *  (The spec lists F1-F8 only; we take F9 to be the measurement of index
 *   speed-ups described in its introduction.)
 *
 *  4. QUERY LANGUAGE  (keywords and fields not case-sensitive; quote text
 *     with spaces, e.g. home = "Man City")
 *  <cond> :=  <field> =|!=|<|<=|>|>= <value>  |  <field> BETWEEN <a> AND <b>
 *          |  <field> CONTAINS <text>         -- join with AND or OR, not both
 *  HELP [command]                        HELP FIND
 *  FIELDS                                FIELDS
 *  SHOW <id>                             SHOW 130
 *  LIST [LIMIT n|ALL]                    LIST LIMIT 5
 *  FIND <conds> [ORDER BY <f> [DESC]] [LIMIT n]
 *                                        FIND home = Arsenal AND home_goals >= 3
 *  SORT <field> [ASC|DESC] [LIMIT n]     SORT home_shots DESC LIMIT 10
 *  TOP | BOTTOM <k> <field>              TOP 5 home_goals
 *  MIN | MAX <field>                     MAX away_goals
 *  COUNT [WHERE <conds>]                 COUNT WHERE result = D
 *  AVG <field> [WHERE <conds>]           AVG home_goals WHERE home = Liverpool
 *  INSERT <field>=<value> ...            INSERT date=2025-06-01 home=Liverpool ...
 *  UPDATE <id> SET <field>=<value> ...   UPDATE 381 SET home_goals=8
 *  DELETE <id>                           DELETE 381
 *  SAVE [file]                           SAVE
 *  CREATE | DROP  HASH|AVL INDEX ON <f>  CREATE AVL INDEX ON home_goals
 *  INDEXES                               INDEXES
 *  TREE <field>                          TREE home_goals
 *  COLUMNS ALL | <field> ...             COLUMNS id date home away
 *  RUN <file>                            RUN tests/sample_commands.txt
 *  BENCHMARK <cond> | SORT <f> [SCALE n] BENCHMARK home = Arsenal SCALE 50
 *  EXIT | QUIT                           EXIT
 *
 *  5. MEASUREMENTS (F9)  BENCHMARK, g++ -O2, Linux; times in microseconds,
 *     typical values (they varied about +/-20% between runs)
 *    query                    380 records           38,000 records (SCALE 100)
 *    id = 200 (unique)        scan 1.3   HASH 0.02  scan 640    HASH 0.05  AVL 0.16
 *    home_goals >= 5 (1.8%)   scan 1.4   AVL 0.09   scan 725    AVL 1.1
 *    date in Dec 2024 (16%)   scan 3.9   AVL 0.5    scan 1,090  AVL 9.3
 *    SORT home_shots          scan 13-24 AVL 0.8    scan 5,600  AVL 68
 *  - A scan grows linearly with the data (even faster at 38,000 because the
 *    data no longer fits the CPU cache); a hash lookup stays flat (O(1));
 *    an AVL lookup grows slowly (O(log n)).
 *  - The fewer records match, the bigger the gain: about 700x at 1.8% of
 *    the rows, 120x at 16%.
 *  - When many records match, both indexes mostly pay for copying results.
 *  - Building an index costs a few scans (3 ms at 38,000) and slows every
 *    insert/update/delete, so only fields that are queried should be indexed.
 *  - At 380 records every query takes under 25 us; indexes matter as the
 *    data grows.
 *
 *  6. BUILD AND RUN  (C++17, no libraries, from the project folder)
 *    g++ -std=c++17 -O2 -Iinclude src/main.cpp src/AvlIndex.cpp src/AvlTree.cpp
 *        src/Benchmark.cpp src/CommandParser.cpp src/CommandShell.cpp
 *        src/Database.cpp src/HashIndex.cpp src/Index.cpp src/Query.cpp
 *        src/QueryEngine.cpp src/ResultPrinter.cpp src/Schema.cpp
 *        src/Sorting.cpp src/TextUtils.cpp src/Value.cpp -o minidb
 *    ./minidb                                   (Windows: minidb.exe)
 *    ./minidb --run tests/sample_commands.txt   (runs the demo file, exits)
 *  Paths are relative; data/ is also found when run from a build folder.
 *  Limitations: AND and OR cannot be mixed (no parentheses); for AND the
 *  planner prefers an indexed "=" over an indexed range even if the range is
 *  smaller; dates must be YYYY-MM-DD; indexes are rebuilt at start-up;
 *  deleting a record is O(n) in the record array; BENCHMARK SCALE <= 100.
 *
 *  7. TEAM CONTRIBUTIONS
 *
 *  Omar Gadallah:
 *  Record management, Index ADT, hash table implementation,
 *  hash indexing and index management (F2, F3, F4, F6).
 *
 *  Nasser Hagras:
 *  AVL tree implementation, tree balancing, range searches,
 *  sorted results, top-k queries and performance
 *  benchmarking (F5, F9).
 *
 *  Ahmad Fahim:
 *  Dataset preparation, query language, command parsing,
 *  input validation and console interface (F1, F7, F8).
 *
 *  All team members:
 *  Testing, debugging, documentation and final integration.
 *
 * =============================================================================
 */

#include "CommandShell.h"
#include "Database.h"
#include "TextUtils.h"

#include <iostream>
#include <string>
#include <vector>

using namespace std;

namespace {

const char* const kDefaultDataPath = "data/dataset.txt";

void printUsage(const char* program) {
    cout << "Usage:\n"
              << "  " << program << "                          interactive shell on " << kDefaultDataPath << "\n"
              << "  " << program << " <dataset-file>           interactive shell on another dataset file\n"
              << "  " << program << " --run <command-file>     run a command file, then exit\n"
              << "  " << program << " --help                   show this help\n"
              << "Files are looked up from the current folder and up to two folders above it.\n";
}

}  // namespace

int main(int argc, char* argv[]) {
    string dataPath = kDefaultDataPath;
    string commandFile;
    for (int i = 1; i < argc; ++i) {
        const string arg = argv[i];
        if (arg == "--help" || arg == "-h") {
            printUsage(argv[0]);
            return 0;
        }
        if (arg == "--run") {
            if (i + 1 >= argc) {
                cerr << "--run needs a file name.\n";
                printUsage(argv[0]);
                return 1;
            }
            commandFile = argv[++i];
        } else if (!arg.empty() && arg[0] == '-') {
            cerr << "Unknown option " << arg << "\n";
            printUsage(argv[0]);
            return 1;
        } else {
            dataPath = arg;
        }
    }

    Database db;
    vector<string> warnings;
    string error;
    const string resolved = textutils::resolveProjectPath(dataPath);
    if (!db.load(resolved, warnings, error)) {
        cerr << "Cannot load the dataset: " << error << "\n"
                  << "Run the program from the project folder (the one containing data/), or give the\n"
                  << "dataset path as the first argument.\n";
        return 1;
    }
    for (const string& w : warnings) cout << "  warning: " << w << '\n';
    cout << "Mini Database: loaded " << db.recordCount() << " records with " << db.schema().size()
              << " fields from " << resolved << "\n";

    CommandShell shell(db, cout);
    if (!commandFile.empty()) return shell.runFile(commandFile, 0) ? 0 : 1;
    return shell.runInteractive();
}
