#ifndef MINIDB_HASH_TABLE_H
#define MINIDB_HASH_TABLE_H

#include "Value.h"

#include <cstddef>
#include <vector>
using namespace std;

/*
 * HashTable<Mapped> — our own hash table (F4), keyed by Value, using separate
 * chaining: every bucket is a singly linked list of nodes.
 *
 * Used by HashIndex (Mapped = list of record pointers that share one value)
 * and by the query engine to remove duplicates in OR queries.
 *
 * Why separate chaining (and not open addressing) for a database index:
 *  - deletions are frequent (DELETE / UPDATE) and chaining deletes by simply
 *    unlinking a node, with no tombstones that slow later searches;
 *  - one node per DISTINCT value plus a list of records means that 150
 *    matches with result = "H" cost one node, not 150 probes, so many
 *    records sharing a value (F4 duplicates) are handled naturally.
 *
 * Growth: when distinct keys / buckets would exceed 0.75 the bucket array
 * grows to the next prime >= 2 * size + 1 and all nodes are relinked (nodes
 * themselves are reused, never copied). With chaining, the expected chain
 * length equals the load factor, so 0.75 keeps a successful search near 1.4
 * node visits while not wasting much memory. Prime bucket counts make
 * "hash % buckets" depend on every bit of the hash.
 */
template <typename Mapped>
class HashTable
{
public:
    static constexpr double kMaxLoadFactor = 0.75;

    explicit HashTable(size_t initialBuckets = 17) : buckets_(nextPrime(initialBuckets < 3 ? 3 : initialBuckets), nullptr) {}
    ~HashTable() { clear(); }

    // A table owns its nodes, so copying would double-free; it is forbidden.
    HashTable(const HashTable &) = delete;
    HashTable &operator=(const HashTable &) = delete;

    Mapped *find(const Value &key)
    {
        Node *node = findNode(key);
        return node == nullptr ? nullptr : &node->mapped;
    }
    const Mapped *find(const Value &key) const
    {
        const Node *node = findNode(key);
        return node == nullptr ? nullptr : &node->mapped;
    }

    // Returns the mapped value for key, inserting a default one if missing.
    Mapped &getOrInsert(const Value &key, bool *inserted = nullptr)
    {
        if (Node *existing = findNode(key))
        {
            if (inserted != nullptr)
                *inserted = false;
            return existing->mapped;
        }
        if (static_cast<double>(count_ + 1) > kMaxLoadFactor * static_cast<double>(buckets_.size()))
        {
            grow();
        }
        const size_t b = bucketOf(key);
        Node *node = new Node(key, buckets_[b]);
        buckets_[b] = node;
        ++count_;
        if (inserted != nullptr)
            *inserted = true;
        return node->mapped;
    }

    bool remove(const Value &key)
    {
        const size_t b = bucketOf(key);
        Node *previous = nullptr;
        for (Node *node = buckets_[b]; node != nullptr; previous = node, node = node->next)
        {
            if (node->key.equals(key))
            {
                if (previous == nullptr)
                {
                    buckets_[b] = node->next;
                }
                else
                {
                    previous->next = node->next;
                }
                delete node;
                --count_;
                return true;
            }
        }
        return false;
    }

    void clear()
    {
        for (Node *&head : buckets_)
        {
            while (head != nullptr)
            {
                Node *next = head->next;
                delete head;
                head = next;
            }
        }
        count_ = 0;
    }

    template <typename Visitor>
    void forEach(Visitor visit) const
    {
        for (const Node *head : buckets_)
        {
            for (const Node *node = head; node != nullptr; node = node->next)
                visit(node->key, node->mapped);
        }
    }

    size_t size() const { return count_; }
    size_t bucketCount() const { return buckets_.size(); }
    double loadFactor() const { return static_cast<double>(count_) / static_cast<double>(buckets_.size()); }
    size_t resizeCount() const { return resizeCount_; }

    size_t usedBuckets() const
    {
        size_t used = 0;
        for (const Node *head : buckets_)
        {
            if (head != nullptr)
                ++used;
        }
        return used;
    }

    size_t longestChain() const
    {
        size_t longest = 0;
        for (const Node *head : buckets_)
        {
            size_t length = 0;
            for (const Node *node = head; node != nullptr; node = node->next)
                ++length;
            if (length > longest)
                longest = length;
        }
        return longest;
    }

private:
    struct Node
    {
        Node(const Value &k, Node *n) : key(k), mapped(), next(n) {}
        Value key;
        Mapped mapped;
        Node *next;
    };

    vector<Node *> buckets_;
    size_t count_ = 0;
    size_t resizeCount_ = 0;

    size_t bucketOf(const Value &key) const { return static_cast<size_t>(key.hash() % buckets_.size()); }

    Node *findNode(const Value &key) const
    {
        for (Node *node = buckets_[bucketOf(key)]; node != nullptr; node = node->next)
        {
            if (node->key.equals(key))
                return node;
        }
        return nullptr;
    }

    void grow()
    {
        vector<Node *> old(nextPrime(buckets_.size() * 2 + 1), nullptr);
        old.swap(buckets_); // buckets_ is now the larger, empty array
        for (Node *head : old)
        {
            while (head != nullptr)
            {
                Node *next = head->next;
                const size_t b = bucketOf(head->key);
                head->next = buckets_[b];
                buckets_[b] = head;
                head = next;
            }
        }
        ++resizeCount_;
    }

    static bool isPrime(size_t n)
    {
        if (n < 2)
            return false;
        if (n % 2 == 0)
            return n == 2;
        for (size_t d = 3; d * d <= n; d += 2)
        {
            if (n % d == 0)
                return false;
        }
        return true;
    }

    static size_t nextPrime(size_t n)
    {
        while (!isPrime(n))
            ++n;
        return n;
    }
};

#endif
