#include "Schema.h"

#include "TextUtils.h"

using namespace std;

bool Schema::parseHeader(const string& line, string& error) {
    fields_.clear();
    for (const string& part : textutils::split(line, '|')) {
        const vector<string> pieces = textutils::split(part, ':');
        if (pieces.size() < 2 || pieces.size() > 3) {
            error = "schema entry \"" + part + "\" must look like name:type or name:type:label";
            return false;
        }
        Field f;
        f.name = textutils::trim(pieces[0]);
        const string type = textutils::toLower(textutils::trim(pieces[1]));
        f.label = pieces.size() == 3 ? textutils::trim(pieces[2]) : f.name;
        if (f.name.empty() || f.label.empty()) {
            error = "schema entry \"" + part + "\" has an empty name or label";
            return false;
        }
        for (char c : f.name) {
            if (!textutils::isIdentifierChar(c)) {
                error = "field name \"" + f.name + "\" may only use letters, digits and _";
                return false;
            }
        }
        if (type == "num" || type == "number") {
            f.type = FieldType::Number;
        } else if (type == "text") {
            f.type = FieldType::Text;
        } else {
            error = "field \"" + f.name + "\" has unknown type \"" + type + "\" (use num or text)";
            return false;
        }
        size_t existing = 0;
        if (findField(f.name, existing) || findField(f.label, existing)) {
            error = "field name or label \"" + f.name + "\" is used twice";
            return false;
        }
        fields_.push_back(f);
    }
    if (fields_.empty() || textutils::toLower(fields_[0].name) != "id" || fields_[0].type != FieldType::Number) {
        error = "the first field must be the numeric unique key, declared as id:num";
        return false;
    }
    return true;
}

string Schema::headerLine() const {
    string line;
    for (size_t i = 0; i < fields_.size(); ++i) {
        if (i > 0) line += '|';
        line += fields_[i].name + ':' + (fields_[i].type == FieldType::Number ? "num" : "text") + ':' + fields_[i].label;
    }
    return line;
}

bool Schema::findField(const string& nameOrLabel, size_t& index) const {
    const string wanted = textutils::toLower(nameOrLabel);
    for (size_t i = 0; i < fields_.size(); ++i) {
        if (textutils::toLower(fields_[i].name) == wanted || textutils::toLower(fields_[i].label) == wanted) {
            index = i;
            return true;
        }
    }
    return false;
}
