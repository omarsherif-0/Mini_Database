#include "Benchmark.h"

#include "Index.h"
#include "Sorting.h"
#include "TextUtils.h"

#include <chrono>
#include <memory>
#include <ostream>

using namespace std;

namespace {

typedef chrono::steady_clock Clock;

// The data used by one experiment: the database's records, or copies of them.
struct TestData {
    vector<unique_ptr<Record>> copies;  // owns the copies when scale > 1
    vector<Record*> records;
};

TestData buildData(const Database& db, size_t scale) {
    TestData data;
    long nextId = 1;
    db.forEachRecord([&](Record* r) { data.records.push_back(r); });
    if (scale <= 1) return data;
    const vector<Record*> originals = data.records;
    data.records.clear();
    for (size_t copy = 0; copy < scale; ++copy) {
        for (Record* r : originals) {
            vector<Value> values;
            for (size_t f = 0; f < r->fieldCount(); ++f) values.push_back(r->get(f));
            values[0] = Value::number(static_cast<double>(nextId++));  // copies need unique ids
            data.copies.push_back(unique_ptr<Record>(new Record(values)));
            data.records.push_back(data.copies.back().get());
        }
    }
    return data;
}

// Runs `query` repeatedly and returns the average time in microseconds.
template <typename Query>
double averageMicroseconds(Query query, size_t repetitions, size_t& resultCount) {
    size_t sink = 0;
    const Clock::time_point start = Clock::now();
    for (size_t i = 0; i < repetitions; ++i) sink += query();
    const double total = chrono::duration<double, micro>(Clock::now() - start).count();
    resultCount = sink / repetitions;
    return total / static_cast<double>(repetitions);
}

unique_ptr<Index> buildIndex(IndexKind kind, const Database& db, size_t field,
                                  const vector<Record*>& records, double& milliseconds) {
    const Clock::time_point start = Clock::now();
    unique_ptr<Index> index = createIndex(kind, db.schema().field(field).name, field);
    for (Record* r : records) index->insert(r->get(field), r);
    milliseconds = chrono::duration<double, milli>(Clock::now() - start).count();
    return index;
}

void printRow(ostream& out, const string& method, size_t results, double micro, size_t examined,
              double scanMicro) {
    out << "  " << textutils::padRight(method, 26) << textutils::padLeft(to_string(results), 8)
        << textutils::padLeft(textutils::formatFixed(micro, 2) + " us", 14)
        << textutils::padLeft(to_string(examined), 11)
        << textutils::padLeft(textutils::formatFixed(micro > 0 ? scanMicro / micro : 0.0, 1) + "x", 11) << '\n';
}

void printHeader(ostream& out) {
    out << "  " << textutils::padRight("method", 26) << textutils::padLeft("results", 8)
        << textutils::padLeft("time/query", 14) << textutils::padLeft("examined", 11) << textutils::padLeft("speed-up", 11)
        << '\n'
        << "  " << string(70, '-') << '\n';
}

// The repetition count targets about two million record visits for the
// slowest method (a few tens of milliseconds), so even sub-microsecond index
// lookups are measured over thousands of runs and timer noise averages out.
size_t repetitionsFor(size_t recordCount) {
    const size_t reps = 2000000 / (recordCount == 0 ? 1 : recordCount);
    return reps < 10 ? 10 : (reps > 5000 ? 5000 : reps);
}

}  // namespace

void Benchmark::runCondition(const Condition& condition, size_t scale) const {
    const TestData data = buildData(db_, scale);
    const size_t n = data.records.size();
    const size_t reps = repetitionsFor(n);
    out_ << "Benchmark: " << condition.describe(db_.schema()) << "  on " << n << " records (scale " << scale << ", "
         << reps << " repetitions per method)\n";

    double hashBuild = 0.0, avlBuild = 0.0;
    unique_ptr<Index> hash;
    if (condition.op == CompareOp::Equal) hash = buildIndex(IndexKind::Hash, db_, condition.field, data.records, hashBuild);
    unique_ptr<Index> avl = buildIndex(IndexKind::Avl, db_, condition.field, data.records, avlBuild);

    size_t scanCount = 0, hashCount = 0, avlCount = 0;
    const double scanTime = averageMicroseconds(
        [&]() {
            size_t found = 0;
            for (Record* r : data.records) {
                if (condition.matches(*r)) ++found;
            }
            return found;
        },
        reps, scanCount);
    printHeader(out_);
    printRow(out_, "full scan", scanCount, scanTime, n, scanTime);

    if (hash) {
        const double t = averageMicroseconds([&]() { return hash->findEqual(condition.value).size(); }, reps, hashCount);
        printRow(out_, "HASH index", hashCount, t, hashCount, scanTime);
    } else {
        out_ << "  " << textutils::padRight("HASH index", 26) << "  not applicable: a hash index cannot answer ranges\n";
    }
    const double avlTime = averageMicroseconds(
        [&]() {
            return condition.op == CompareOp::Equal ? avl->findEqual(condition.value).size()
                                                    : avl->findRange(condition.toRange()).size();
        },
        reps, avlCount);
    printRow(out_, "AVL index", avlCount, avlTime, avlCount, scanTime);

    const bool agree = scanCount == avlCount && (!hash || scanCount == hashCount);
    out_ << "  index build time: " << (hash ? "HASH " + textutils::formatFixed(hashBuild, 3) + " ms, " : string())
         << "AVL " + textutils::formatFixed(avlBuild, 3) << " ms   |   all methods return the same records: "
         << (agree ? "yes" : "NO") << '\n';
}

void Benchmark::runSort(size_t field, size_t scale) const {
    const TestData data = buildData(db_, scale);
    const size_t n = data.records.size();
    const size_t reps = repetitionsFor(n * 8);  // sorting is heavier than a scan
    out_ << "Benchmark: SORT " << db_.schema().field(field).name << "  on " << n << " records (scale " << scale << ", "
         << reps << " repetitions per method)\n";
    double avlBuild = 0.0;
    unique_ptr<Index> avl = buildIndex(IndexKind::Avl, db_, field, data.records, avlBuild);

    size_t scanCount = 0, avlCount = 0;
    bool sameOrder = true;
    const double scanTime = averageMicroseconds(
        [&]() {
            vector<Record*> copy = data.records;
            RecordSorter::sortByField(copy, field, true);
            return copy.size();
        },
        reps, scanCount);
    const double avlTime = averageMicroseconds([&]() { return avl->sorted(true, 0).size(); }, reps, avlCount);

    // Both are stable, so the two orders must be identical record by record.
    vector<Record*> a = data.records;
    RecordSorter::sortByField(a, field, true);
    const vector<Record*> b = avl->sorted(true, 0);
    sameOrder = a.size() == b.size();
    for (size_t i = 0; sameOrder && i < a.size(); ++i) sameOrder = a[i] == b[i];

    printHeader(out_);
    printRow(out_, "full scan + merge sort", scanCount, scanTime, n, scanTime);
    printRow(out_, "AVL in-order traversal", avlCount, avlTime, avlCount, scanTime);
    out_ << "  AVL build time: " << textutils::formatFixed(avlBuild, 3)
         << " ms   |   identical order from both methods: " << (sameOrder ? "yes" : "NO") << '\n';
}
