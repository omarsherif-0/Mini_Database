#ifndef MINIDB_COMMAND_SHELL_H
#define MINIDB_COMMAND_SHELL_H

#include "CommandParser.h"
#include "Database.h"
#include "QueryEngine.h"
#include "ResultPrinter.h"

#include <iosfwd>
#include <string>
#include <vector>
using namespace std;

/*
 * CommandShell — the console user interface (F8) and command executor (F7).
 *
 * Reads command lines (typed interactively or taken from a file with RUN),
 * parses them with CommandParser, runs them through the QueryEngine or the
 * Database, and prints the results with ResultPrinter. Every error - a parse
 * error, an unknown id, a duplicate index - is caught here and shown as a
 * message; the shell then simply waits for the next command, so no input can
 * crash it or trap it in a loop. End of input always ends the session.
 *
 * RUN files may contain RUN commands themselves; nesting is limited to
 * kMaxRunDepth so a file that runs itself cannot recurse forever.
 */
class CommandShell
{
public:
    static const int kMaxRunDepth = 4;

    CommandShell(Database &database, ostream &out);

    int runInteractive();
    // Executes every line of a file, echoing each command before its output.
    bool runFile(const string &path, int depth);

private:
    Database &db_;
    ostream &out_;
    QueryEngine engine_;
    CommandParser parser_;
    ResultPrinter printer_;
    vector<size_t> columns_; // fields shown in result tables (empty = all)

    // Returns false when the command asks to leave the session.
    bool execute(const string &line, int depth);
    void dispatch(const Command &cmd, int depth, bool &keepGoing);

    void showResult(const QueryResult &result, bool hasLimit, size_t limit);
    void doHelp(const string &topic) const;
    void doFields() const;
    void doShow(long id);
    void doFind(const Command &cmd);
    void doCountOrAvg(const Command &cmd);
    void doInsert(const Command &cmd);
    void doUpdate(const Command &cmd);
    void doDelete(long id);
    void doSave(const string &file);
    void doCreateIndex(const Command &cmd);
    void doDropIndex(const Command &cmd);
    void doIndexes() const;
    void doTree(size_t field) const;
    void doColumns(const Command &cmd);
    void doBenchmark(const Command &cmd) const;
    bool confirmExit();
};

#endif
