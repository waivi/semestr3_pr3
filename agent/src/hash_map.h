#ifndef HASH_MAP_H
#define HASH_MAP_H

#include "vector.h"
#include <string>
#include <utility>

template<typename K, typename V>  
struct HashNode {
    std::string key;  
    V value;
    HashNode* next;
    
    HashNode(const std::string& k, const V& v) : key(k), value(v), next(nullptr) {}
};

template<typename K, typename V>  
class HashMap {
private:
    Vector<HashNode<K, V>*> table;
    size_t size_;
    size_t capacity_;
    
    size_t hash(const std::string& key) const {
        size_t hash = 5381;
        for (size_t i = 0; i < key.size(); ++i) {
            hash = ((hash << 5) + hash) + key[i];
        }
        return hash % capacity_;
    }

public:
    HashMap(size_t capacity = 16) : size_(0), capacity_(capacity) {
        table.resize(capacity_, nullptr);
    }

    HashMap(const HashMap& other) : size_(0), capacity_(other.capacity_) {
        table.resize(capacity_, nullptr);
        for (size_t i = 0; i < other.capacity_; ++i) {
            HashNode<K, V>* current = other.table[i];
            while (current != nullptr) {
                put(current->key, current->value);
                current = current->next;
            }
        }
    }

    HashMap& operator=(const HashMap& other) {
        if (this != &other) {
            clear();
            capacity_ = other.capacity_;
            table.resize(capacity_, nullptr);
            for (size_t i = 0; i < other.capacity_; ++i) {
                HashNode<K, V>* current = other.table[i];
                while (current != nullptr) {
                    put(current->key, current->value);
                    current = current->next;
                }
            }
        }
        return *this;
    }

    ~HashMap() {
        clear();
    }

    void put(const K& key, const V& value) {  
        size_t index = hash(key);
        HashNode<K, V>* current = table[index];
        
        while (current != nullptr) {
            if (current->key == key) {
                current->value = value;
                return;
            }
            current = current->next;
        }
        HashNode<K, V>* new_node = new HashNode<K, V>(key, value);
        new_node->next = table[index];
        table[index] = new_node;
        size_++;
    }

    bool get(const K& key, V& value) const {  
        size_t index = hash(key);
        HashNode<K, V>* current = table[index];
        
        while (current != nullptr) {
            if (current->key == key) {
                value = current->value;
                return true;
            }
            current = current->next;
        }
        return false;
    }

    bool remove(const K& key) {  
        size_t index = hash(key);
        HashNode<K, V>* current = table[index];
        HashNode<K, V>* prev = nullptr;
        
        while (current != nullptr) {
            if (current->key == key) {
                if (prev == nullptr) {
                    table[index] = current->next;
                } else {
                    prev->next = current->next;
                }
                delete current;
                size_--;
                return true;
            }
            prev = current;
            current = current->next;
        }
        return false;
    }

    void clear() {
        for (size_t i = 0; i < capacity_; ++i) {
            HashNode<K, V>* current = table[i];
            while (current != nullptr) {
                HashNode<K, V>* next = current->next;
                delete current;
                current = next;
            }
            table[i] = nullptr;
        }
        size_ = 0;
    }

    size_t size() const { return size_; }
    size_t capacity() const { return capacity_; }
    
    Vector<std::pair<std::string, V>> items() const {
        Vector<std::pair<std::string, V>> result;
        for (size_t i = 0; i < capacity_; ++i) {
            HashNode<K, V>* current = table[i];
            while (current != nullptr) {
                result.push_back(std::make_pair(current->key, current->value));
                current = current->next;
            }
        }
        return result;
    }
};

#endif