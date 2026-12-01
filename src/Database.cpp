#include "Database.h"

#include "TextUtils.h"

#include <cmath>
#include <fstream>

using namespace std;

namespace {

const double kMaxId = 2000000000.0;

}  // namespace

bool Database::load(const string& path, vector<string>& warnings, string& error) {
    ifstream in(path);
    if (!in) {
        error = "cannot open \"" + path + "\"";
        return false;
    }
    path_ = path;
    records_.clear();
    indexes_.clear();
    headerComments_.clear();

    string line;
    int lineNumber = 0;
    bool haveSchema = false;
    while (getline(in, line)) {
        ++lineNumber;
        if (!line.empty() && line.back() == '\r') line.pop_back();
        const string trimmed = textutils::trim(line);
        if (trimmed.empty()) continue;
        if (trimmed[0] == '#') {
            if (!haveSchema) headerComments_.push_back(line);
            continue;
        }
        if (!haveSchema) {
            if (!schema_.parseHeader(trimmed, error)) {
                error = "line " + to_string(lineNumber) + ": " + error;
                return false;
            }
            haveSchema = true;
            // The primary index must exist before the first record arrives.
            indexes_.push_back(::createIndex(IndexKind::Hash, schema_.field(Schema::kIdField).name, Schema::kIdField));
            continue;
        }
        const vector<string> parts = textutils::split(trimmed, '|');
        const string where = "line " + to_string(lineNumber) + ": ";
        if (parts.size() != schema_.size()) {
            warnings.push_back(where + "expected " + to_string(schema_.size()) + " fields but found " +
                               to_string(parts.size()) + "; record skipped");
            continue;
        }
        vector<Value> values;
        string problem;
        bool ok = true;
        for (size_t f = 0; f < parts.size() && ok; ++f) {
            Value v;
            if (!Value::parse(parts[f], schema_.field(f).type, v, problem) || !validateValue(f, v, problem)) {
                warnings.push_back(where + "field " + schema_.field(f).name + ": " + problem + "; record skipped");
                ok = false;
            } else {
                values.push_back(v);
            }
        }
        if (!ok) continue;
        if (!addRecordInternal(values, problem)) warnings.push_back(where + problem + "; record skipped");
    }
    if (!haveSchema) {
        error = "the file has no schema line (e.g. id:num|name:text|...)";
        return false;
    }
    modified_ = false;
    return true;
}

bool Database::save(const string& path, string& message) {
    const string target = path.empty() ? path_ : path;
    ofstream out(target);
    if (!out) {
        message = "cannot open \"" + target + "\" for writing";
        return false;
    }
    for (const string& comment : headerComments_) out << comment << '\n';
    out << schema_.headerLine() << '\n';
    for (const unique_ptr<Record>& r : records_) {
        for (size_t f = 0; f < schema_.size(); ++f) {
            if (f > 0) out << '|';
            out << r->get(f).toString();
        }
        out << '\n';
    }
    out.flush();
    if (!out) {
        message = "writing \"" + target + "\" failed";
        return false;
    }
    if (target == path_) modified_ = false;
    message = to_string(records_.size()) + " records saved to " + target;
    return true;
}

bool Database::validateValue(size_t field, const Value& value, string& error) const {
    if (value.type() != schema_.field(field).type) {
        error = "wrong type for field " + schema_.field(field).name;
        return false;
    }
    if (field == Schema::kIdField) {
        const double id = value.asNumber();
        if (id != floor(id) || id < 1 || id > kMaxId) {
            error = "id must be a whole number from 1 to 2000000000";
            return false;
        }
    }
    return true;
}

Record* Database::findById(long id) const {
    if (indexes_.empty()) return nullptr;
    const vector<Record*> found = indexes_[0]->findEqual(Value::number(static_cast<double>(id)));
    return found.empty() ? nullptr : found[0];
}

long Database::nextFreeId() const {
    long highest = 0;
    for (const unique_ptr<Record>& r : records_) {
        if (r->id() > highest) highest = r->id();
    }
    return highest + 1;
}

bool Database::addRecordInternal(const vector<Value>& values, string& error) {
    if (values.size() != schema_.size()) {
        error = "a record needs exactly " + to_string(schema_.size()) + " values";
        return false;
    }
    if (indexes_[0]->countEqual(values[Schema::kIdField]) > 0) {
        error = "id " + values[Schema::kIdField].toString() + " already exists (ids must be unique)";
        return false;
    }
    records_.push_back(unique_ptr<Record>(new Record(values)));
    addToIndexes(records_.back().get());
    return true;
}

bool Database::insertRecord(const vector<Value>& values, string& error) {
    for (size_t f = 0; f < values.size() && f < schema_.size(); ++f) {
        if (!validateValue(f, values[f], error)) return false;
    }
    if (!addRecordInternal(values, error)) return false;
    modified_ = true;
    return true;
}

bool Database::updateRecord(long id, const vector<pair<size_t, Value>>& changes, string& error) {
    Record* record = findById(id);
    if (record == nullptr) {
        error = "no record has id " + to_string(id);
        return false;
    }
    for (const pair<size_t, Value>& change : changes) {
        if (change.first == Schema::kIdField) {
            error = "the id of a record cannot be changed (delete and insert instead)";
            return false;
        }
        if (change.first >= schema_.size() || !validateValue(change.first, change.second, error)) return false;
    }
    for (const pair<size_t, Value>& change : changes) {
        const Value oldValue = record->get(change.first);
        if (oldValue.equals(change.second) && oldValue.toString() == change.second.toString()) continue;
        // Every index on this field must move the record from the old key to
        // the new one; indexes on other fields are unaffected.
        for (unique_ptr<Index>& index : indexes_) {
            if (index->fieldIndex() == change.first) index->remove(oldValue, record);
        }
        record->set(change.first, change.second);
        for (unique_ptr<Index>& index : indexes_) {
            if (index->fieldIndex() == change.first) index->insert(change.second, record);
        }
    }
    modified_ = true;
    return true;
}

bool Database::deleteRecord(long id, string& error) {
    Record* record = findById(id);
    if (record == nullptr) {
        error = "no record has id " + to_string(id);
        return false;
    }
    removeFromIndexes(record);  // first, while the record still exists
    for (size_t i = 0; i < records_.size(); ++i) {
        if (records_[i].get() == record) {
            records_.erase(records_.begin() + static_cast<ptrdiff_t>(i));
            break;
        }
    }
    modified_ = true;
    return true;
}

void Database::addToIndexes(Record* record) {
    for (unique_ptr<Index>& index : indexes_) index->insert(record->get(index->fieldIndex()), record);
}

void Database::removeFromIndexes(Record* record) {
    for (unique_ptr<Index>& index : indexes_) index->remove(record->get(index->fieldIndex()), record);
}

bool Database::createIndex(IndexKind kind, size_t field, string& error) {
    if (field >= schema_.size()) {
        error = "unknown field";
        return false;
    }
    if (indexOn(field, kind) != nullptr) {
        error = "there is already a " + indexKindName(kind) + " index on " + schema_.field(field).name;
        return false;
    }
    unique_ptr<Index> index = ::createIndex(kind, schema_.field(field).name, field);
    for (const unique_ptr<Record>& r : records_) index->insert(r->get(field), r.get());
    // release() hands the index over to a new owner without needing move().
    indexes_.push_back(unique_ptr<Index>(index.release()));
    return true;
}

bool Database::dropIndex(IndexKind kind, size_t field, string& error) {
    for (size_t i = 0; i < indexes_.size(); ++i) {
        if (indexes_[i]->fieldIndex() == field && indexes_[i]->kind() == kind) {
            if (i == 0) {
                error = "the primary HASH index on id keeps ids unique and cannot be dropped";
                return false;
            }
            indexes_.erase(indexes_.begin() + static_cast<ptrdiff_t>(i));
            return true;
        }
    }
    error = "there is no " + indexKindName(kind) + " index on " + (field < schema_.size() ? schema_.field(field).name : "that field");
    return false;
}

const Index* Database::indexOn(size_t field, IndexKind kind) const {
    for (const unique_ptr<Index>& index : indexes_) {
        if (index->fieldIndex() == field && index->kind() == kind) return index.get();
    }
    return nullptr;
}

const Index* Database::bestIndexFor(size_t field, IndexCapability capability) const {
    const Index* best = nullptr;
    for (const unique_ptr<Index>& index : indexes_) {
        if (index->fieldIndex() != field || !index->supports(capability)) continue;
        if (best == nullptr) best = index.get();
        // For exact matches prefer the hash index: O(1) instead of O(log n).
        if (capability == IndexCapability::ExactMatch && index->kind() == IndexKind::Hash) best = index.get();
    }
    return best;
}

vector<const Index*> Database::indexes() const {
    vector<const Index*> list;
    for (const unique_ptr<Index>& index : indexes_) list.push_back(index.get());
    return list;
}

bool Database::isPrimary(const Index* index) const { return !indexes_.empty() && indexes_[0].get() == index; }
