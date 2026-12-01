#ifndef MINIDB_AVL_TREE_H
#define MINIDB_AVL_TREE_H

#include "Index.h"
#include "Record.h"
#include "Value.h"

#include <string>
#include <vector>
using namespace std;

/*
 * AvlTree — our own self-balancing binary search tree (F5), ordered by Value.
 *
 * Each node holds one DISTINCT key and the list of all records having that
 * key. Duplicates therefore never become extra nodes: with 380 matches and
 * only 10 different values of home_goals the tree has 10 nodes and height 4,
 * and the height depends on the number of distinct values, not of records.
 *
 * Balance: every node stores its height; after each insertion or deletion the
 * nodes on the path back to the root are re-balanced with single or double
 * rotations (LL, RR, LR, RL), so |height(left) - height(right)| <= 1 holds
 * for every node and the height stays below 1.44 * log2(n + 2). Search,
 * insertion and deletion are O(log n); a range or top-k query is
 * O(log n + number of results) because subtrees outside the range are
 * skipped and in-order traversal stops as soon as enough records are found.
 *
 * Recursion is used for insert/remove/traversal: the depth is the tree
 * height, which the AVL property keeps tiny (about 30 even for a billion
 * keys), so there is no risk of stack overflow.
 */
class AvlTree
{
public:
    AvlTree() = default;
    ~AvlTree() { destroy(root_); }
    AvlTree(const AvlTree &) = delete;
    AvlTree &operator=(const AvlTree &) = delete;

    void insert(const Value &key, Record *record);
    // Removes record from key's list; deletes the node when its list empties.
    bool remove(const Value &key, Record *record);
    void clear();

    const vector<Record *> *find(const Value &key) const;

    void collectRange(const Range &range, vector<Record *> &out) const;
    // In-order (ascending) or reverse in-order (descending) listing; stops
    // after `limit` records when limit > 0.
    void collectOrdered(bool ascending, size_t limit, vector<Record *> &out) const;
    const vector<Record *> *minimumRecords() const;
    const vector<Record *> *maximumRecords() const;

    size_t nodeCount() const { return nodeCount_; }
    size_t entryCount() const { return entryCount_; }
    int height() const { return heightOf(root_); }
    size_t rotationCount() const { return rotations_; }

    // Sideways drawing (root on the left, larger keys above). If the tree has
    // more than maxNodes nodes only the top levels are drawn.
    string draw(size_t maxNodes) const;

    // Checks ordering, stored heights and the AVL balance rule everywhere.
    // Used by the self-test; returns false and a reason on any violation.
    bool verify(string &problem) const;

private:
    struct Node
    {
        Node(const Value &k, Record *r) : key(k), records(1, r) {}
        Value key;
        vector<Record *> records;
        Node *left = nullptr;
        Node *right = nullptr;
        int height = 1;
    };

    Node *root_ = nullptr;
    size_t nodeCount_ = 0;
    size_t entryCount_ = 0;
    size_t rotations_ = 0;

    static int heightOf(const Node *n) { return n == nullptr ? 0 : n->height; }
    static void updateHeight(Node *n);
    static int balanceOf(const Node *n) { return heightOf(n->left) - heightOf(n->right); }
    Node *rotateLeft(Node *n);
    Node *rotateRight(Node *n);
    Node *rebalance(Node *n);

    Node *insertAt(Node *node, const Value &key, Record *record);
    Node *eraseNode(Node *node, const Value &key); // removes the whole node
    Node *detachMinimum(Node *node, Node *&minimum);
    static void destroy(Node *node);

    static void rangeAt(const Node *node, const Range &range, vector<Record *> &out);
    static bool orderedAt(const Node *node, bool ascending, size_t limit, vector<Record *> &out);
    static void drawAt(const Node *node, const string &prefix, bool isRight, int depth, int maxDepth,
                       string &out);
    static bool verifyAt(const Node *node, const Value *low, const Value *high, int &height, string &problem);
};

#endif
