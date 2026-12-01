#include "AvlTree.h"

using namespace std;

void AvlTree::updateHeight(Node* n) {
    const int l = heightOf(n->left);
    const int r = heightOf(n->right);
    n->height = 1 + (l > r ? l : r);
}

/*      n                 r
 *     / \               / \
 *    a   r     ->      n   c       (left rotation)
 *       / \           / \
 *      b   c         a   b
 */
AvlTree::Node* AvlTree::rotateLeft(Node* n) {
    Node* r = n->right;
    n->right = r->left;
    r->left = n;
    updateHeight(n);
    updateHeight(r);
    ++rotations_;
    return r;
}

/*        n             l
 *       / \           / \
 *      l   c   ->    a   n       (right rotation)
 *     / \               / \
 *    a   b             b   c
 */
AvlTree::Node* AvlTree::rotateRight(Node* n) {
    Node* l = n->left;
    n->left = l->right;
    l->right = n;
    updateHeight(n);
    updateHeight(l);
    ++rotations_;
    return l;
}

// Restores the AVL rule at n (assuming both subtrees are already AVL trees).
AvlTree::Node* AvlTree::rebalance(Node* n) {
    updateHeight(n);
    const int balance = balanceOf(n);
    if (balance > 1) {                          // left side too tall
        if (balanceOf(n->left) < 0) {           // LR case: make it LL first
            n->left = rotateLeft(n->left);
        }
        return rotateRight(n);                  // LL case
    }
    if (balance < -1) {                         // right side too tall
        if (balanceOf(n->right) > 0) {          // RL case: make it RR first
            n->right = rotateRight(n->right);
        }
        return rotateLeft(n);                   // RR case
    }
    return n;
}

void AvlTree::insert(const Value& key, Record* record) {
    root_ = insertAt(root_, key, record);
    ++entryCount_;
}

AvlTree::Node* AvlTree::insertAt(Node* node, const Value& key, Record* record) {
    if (node == nullptr) {
        ++nodeCount_;
        return new Node(key, record);
    }
    const int c = key.compare(node->key);
    if (c == 0) {
        node->records.push_back(record);  // duplicate value: same node, no rebalancing needed
        return node;
    }
    if (c < 0) {
        node->left = insertAt(node->left, key, record);
    } else {
        node->right = insertAt(node->right, key, record);
    }
    return rebalance(node);
}

bool AvlTree::remove(const Value& key, Record* record) {
    Node* node = root_;
    while (node != nullptr) {
        const int c = key.compare(node->key);
        if (c == 0) break;
        node = c < 0 ? node->left : node->right;
    }
    if (node == nullptr) return false;
    vector<Record*>& list = node->records;
    for (size_t i = 0; i < list.size(); ++i) {
        if (list[i] == record) {
            list.erase(list.begin() + static_cast<ptrdiff_t>(i));
            --entryCount_;
            // Last record with this value: the node itself must go, and the
            // tree is re-balanced on the way back up.
            if (list.empty()) root_ = eraseNode(root_, key);
            return true;
        }
    }
    return false;
}

AvlTree::Node* AvlTree::eraseNode(Node* node, const Value& key) {
    if (node == nullptr) return nullptr;
    const int c = key.compare(node->key);
    if (c < 0) {
        node->left = eraseNode(node->left, key);
    } else if (c > 0) {
        node->right = eraseNode(node->right, key);
    } else {
        if (node->left == nullptr || node->right == nullptr) {
            Node* child = node->left != nullptr ? node->left : node->right;
            delete node;
            --nodeCount_;
            return child;  // a child of an AVL node is itself balanced
        }
        // Two children: replace this node by its in-order successor (the
        // smallest node of the right subtree). We move the successor node
        // itself instead of copying its key and record list.
        Node* successor = nullptr;
        Node* newRight = detachMinimum(node->right, successor);
        successor->left = node->left;
        successor->right = newRight;
        delete node;
        --nodeCount_;
        node = successor;
    }
    return rebalance(node);
}

AvlTree::Node* AvlTree::detachMinimum(Node* node, Node*& minimum) {
    if (node->left == nullptr) {
        minimum = node;
        return node->right;
    }
    node->left = detachMinimum(node->left, minimum);
    return rebalance(node);
}

void AvlTree::destroy(Node* node) {
    if (node == nullptr) return;
    destroy(node->left);
    destroy(node->right);
    delete node;
}

void AvlTree::clear() {
    destroy(root_);
    root_ = nullptr;
    nodeCount_ = 0;
    entryCount_ = 0;
}

const vector<Record*>* AvlTree::find(const Value& key) const {
    const Node* node = root_;
    while (node != nullptr) {
        const int c = key.compare(node->key);
        if (c == 0) return &node->records;
        node = c < 0 ? node->left : node->right;
    }
    return nullptr;
}

void AvlTree::collectRange(const Range& range, vector<Record*>& out) const { rangeAt(root_, range, out); }

void AvlTree::rangeAt(const Node* node, const Range& range, vector<Record*>& out) {
    if (node == nullptr) return;
    // Only go left if smaller keys can still be inside the range, and only go
    // right if larger keys can; that pruning is what makes this O(log n + k).
    const bool keyAboveLow = range.aboveLow(node->key);
    const bool keyBelowHigh = range.belowHigh(node->key);
    if (keyAboveLow) rangeAt(node->left, range, out);
    if (keyAboveLow && keyBelowHigh) {
        for (Record* r : node->records) out.push_back(r);
    }
    if (keyBelowHigh) rangeAt(node->right, range, out);
}

void AvlTree::collectOrdered(bool ascending, size_t limit, vector<Record*>& out) const {
    orderedAt(root_, ascending, limit, out);
}

// Returns false once `limit` records have been collected, which stops the
// whole traversal early (used by top-k).
bool AvlTree::orderedAt(const Node* node, bool ascending, size_t limit, vector<Record*>& out) {
    if (node == nullptr) return true;
    const Node* first = ascending ? node->left : node->right;
    const Node* second = ascending ? node->right : node->left;
    if (!orderedAt(first, ascending, limit, out)) return false;
    for (Record* r : node->records) {
        if (limit > 0 && out.size() >= limit) return false;
        out.push_back(r);
    }
    if (limit > 0 && out.size() >= limit) return false;
    return orderedAt(second, ascending, limit, out);
}

const vector<Record*>* AvlTree::minimumRecords() const {
    const Node* node = root_;
    if (node == nullptr) return nullptr;
    while (node->left != nullptr) node = node->left;
    return &node->records;
}

const vector<Record*>* AvlTree::maximumRecords() const {
    const Node* node = root_;
    if (node == nullptr) return nullptr;
    while (node->right != nullptr) node = node->right;
    return &node->records;
}

string AvlTree::draw(size_t maxNodes) const {
    if (root_ == nullptr) return "(empty tree)\n";
    int maxDepth = 1000;
    string note;
    if (nodeCount_ > maxNodes) {
        maxDepth = 4;  // top 4 levels = at most 15 nodes, always fits a screen
        note = "(the tree has " + to_string(nodeCount_) + " nodes; only the top 4 levels are drawn, "
               "'...' marks a cut subtree)\n";
    }
    string out = note;
    drawAt(root_, "", false, 1, maxDepth, out);
    return out;
}

// Sideways drawing: right subtree above, node, left subtree below. Each line
// shows the key and, in brackets, how many records share it.
void AvlTree::drawAt(const Node* node, const string& prefix, bool isRight, int depth, int maxDepth,
                     string& out) {
    if (node == nullptr) return;
    const string connector = depth == 1 ? "" : (isRight ? "/-- " : "\\-- ");
    if (depth == maxDepth && (node->left != nullptr || node->right != nullptr)) {
        out += prefix + connector + node->key.toString() + " [" + to_string(node->records.size()) + "] ...\n";
        return;
    }
    const string childPrefixAbove = prefix + (depth == 1 ? "" : (isRight ? "    " : "|   "));
    const string childPrefixBelow = prefix + (depth == 1 ? "" : (isRight ? "|   " : "    "));
    drawAt(node->right, childPrefixAbove, true, depth + 1, maxDepth, out);
    out += prefix + connector + node->key.toString() + " [" + to_string(node->records.size()) + "]\n";
    drawAt(node->left, childPrefixBelow, false, depth + 1, maxDepth, out);
}

bool AvlTree::verify(string& problem) const {
    int h = 0;
    return verifyAt(root_, nullptr, nullptr, h, problem);
}

bool AvlTree::verifyAt(const Node* node, const Value* low, const Value* high, int& height, string& problem) {
    if (node == nullptr) {
        height = 0;
        return true;
    }
    if ((low != nullptr && node->key.compare(*low) <= 0) || (high != nullptr && node->key.compare(*high) >= 0)) {
        problem = "key " + node->key.toString() + " is on the wrong side of an ancestor";
        return false;
    }
    if (node->records.empty()) {
        problem = "node " + node->key.toString() + " has no records";
        return false;
    }
    int lh = 0, rh = 0;
    if (!verifyAt(node->left, low, &node->key, lh, problem)) return false;
    if (!verifyAt(node->right, &node->key, high, rh, problem)) return false;
    height = 1 + (lh > rh ? lh : rh);
    if (height != node->height) {
        problem = "stored height of " + node->key.toString() + " is wrong";
        return false;
    }
    if (lh - rh > 1 || rh - lh > 1) {
        problem = "node " + node->key.toString() + " is unbalanced";
        return false;
    }
    return true;
}
