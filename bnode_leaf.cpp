#include "bnode_leaf.h"

using namespace std;

Bnode_leaf::~Bnode_leaf() {
    //Deallocate data and memory stored in the leaf
    for (int i = 0; i < num_values; ++i)
        delete values[i];

}

VALUETYPE Bnode_leaf::merge(Bnode_leaf* rhs) {
    assert(num_values + rhs->getNumValues() < BTREE_LEAF_SIZE);
    assert(rhs->num_values > 0);
    VALUETYPE retVal = rhs->get(0);

    Bnode_leaf* save = next;
    next = next->next;
    if (next) next->prev = this;

    for (int i = 0; i < rhs->getNumValues(); ++i)
        insert(rhs->getData(i));

    rhs->clear();
    return retVal;
}

VALUETYPE Bnode_leaf::redistribute(Bnode_leaf* rhs) {
    //Store the data from both leaf nodes temporarily
    Data* all[2 * BTREE_LEAF_SIZE];
    int count = 0;
    for (int i = 0; i < num_values; ++i)
        all[count++] = values[i];
    for (int i = 0; i < rhs -> num_values; ++i)
        all[count++] = rhs -> values[i];

    clear();
    rhs -> clear();

    //split the data in the middle for balance
    int leftCount = count / 2;
    for (int i = 0; i < leftCount; ++i)
        insert(all[i]);
    for (int i = leftCount; i < count; ++i)
        rhs -> insert(all[i]);

    return rhs -> get(0);
}

Bnode_leaf* Bnode_leaf::split(VALUETYPE insert_value) {
    assert(num_values == BTREE_LEAF_SIZE);

    //Store the data from the leaf node temporarily
    Data* all[BTREE_LEAF_SIZE];
    for (int i = 0; i < BTREE_LEAF_SIZE; ++i)
        all[i] = values[i];

    //Make a new leaf to split the existing data with and insert values
    Bnode_leaf* rhs = new Bnode_leaf;
    rhs -> parent = parent;
    clear();
    for (int i = 0; i < BTREE_LEAF_SIZE / 2; ++i)
        insert(all[i]);
    for (int i = BTREE_LEAF_SIZE / 2; i < BTREE_LEAF_SIZE; ++i)
        rhs -> insert(all[i]);
    if (insert_value < rhs -> get(0))
        insert(insert_value);
    else
        rhs -> insert(insert_value);

    //Update pointers
    rhs -> next = next;
    rhs -> prev = this;
    if (next)
        next -> prev = rhs;
    next = rhs;
    
    return rhs;
}


