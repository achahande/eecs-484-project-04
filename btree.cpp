#include "btree.h"
#include "bnode.h"
#include "bnode_inner.h"
#include "bnode_leaf.h"

#include <cassert>

using namespace std;

const int LEAF_ORDER = BTREE_LEAF_SIZE/2;
const int INNER_ORDER = (BTREE_FANOUT-1)/2;

Btree::Btree() : root(new Bnode_leaf), size(0) {
    // Fill in here if needed
}

Btree::~Btree() {
    //Delete all nodes of the tree and free memory
    vector<Bnode*> nodes;
    nodes.push_back(root);
    while (!nodes.empty()){
        Bnode* node = nodes.back();
        nodes.pop_back();
        Bnode_inner* innerNode = dynamic_cast<Bnode_inner*>(node);
        
        //Preserve the pointers to children before deleting the inner node if there are any
        if (innerNode){
            for (int i = 0; i < innerNode -> getNumChildren(); ++i)
                nodes.push_back(innerNode -> getChild(i));
            delete innerNode;
        } else{
            delete dynamic_cast<Bnode_leaf*>(node);
        }
    }
}

bool Btree::insert(VALUETYPE value) {
    //Making sure that no repeats are inserted
    if (search(value))
        return false;

    //Traverse the tree from the root to find the correct node
    Bnode* node = root;
    while (Bnode_inner* innerNode = dynamic_cast<Bnode_inner*>(node))
        node = innerNode -> getChild(innerNode -> find_value_gt(value));
    Bnode_leaf* leafNode = dynamic_cast<Bnode_leaf*>(node);

    //Check if the leaf node is full and split the node if it is
    //Keep moving upwards towards the root until space is made
    if (leafNode -> getNumValues() < BTREE_LEAF_SIZE){
        leafNode -> insert(value);
    } else{
        Bnode_leaf* newLeafNode = leafNode -> split(value);
        VALUETYPE separator = newLeafNode -> get(0);
        Bnode* left = leafNode;
        Bnode* right = newLeafNode;
        while (left -> parent){
            Bnode_inner* parentNode = left -> parent;
            if (parentNode -> getNumValues() < BTREE_FANOUT - 1){
                int index = parentNode -> insert(separator);
                parentNode -> insert(right, index + 1);
                right -> parent = parentNode;
                right = nullptr;
                break;
            }

            //Promote the middle value after splitting the parent node
            VALUETYPE promoted;
            Bnode_inner* newInnerNode = parentNode -> split(promoted, separator, right);
            left = parentNode;
            right = newInnerNode;
            separator = promoted;
        }

        //If the split is not resolved, make a parent for the two nodes
        if (right){
            Bnode_inner* newRootNode = new Bnode_inner;
            newRootNode -> insert(separator);
            newRootNode -> insert(left, 0);
            newRootNode -> insert(right, 1);
            left -> parent = newRootNode;
            right -> parent = newRootNode;
            root = newRootNode;
        }
    }

    ++size;
    return true;
}

bool Btree::remove(VALUETYPE value) {
    //Go through the tree to find the leaf node where the value we are looking for would be stored
    Bnode* node = root;
    while (Bnode_inner* innerNode = dynamic_cast<Bnode_inner*>(node))
        node = innerNode -> getChild(innerNode -> find_value_gt(value));
    Bnode_leaf* leafNode = dynamic_cast<Bnode_leaf*>(node);

    //Find the value we want to remove
    int index = -1;
    for (int i = 0; i < leafNode -> getNumValues(); ++i){
        if (leafNode -> get(i) == value){
            index = i;
            break;
        }
    }
    if (index == -1)
        return false;

    //Make the leaf again without the targeted value
    Data* remaining[BTREE_LEAF_SIZE];
    int count = 0;
    Data* removed = leafNode -> getData(index);
    for (int i = 0; i < leafNode -> getNumValues(); ++i){
        if (i != index)
            remaining[count++] = leafNode -> getData(i);
    }
    leafNode -> clear();
    for (int i = 0; i < count; ++i)
        leafNode -> insert(remaining[i]);
    delete removed;
    --size;

    //Find and update the ancestor separator using the smallest value in the subtree
    auto refresh = [](Bnode* current){
        while (current -> parent){
            Bnode_inner* parent = current -> parent;
            int childIndex = parent -> find_child(current);
            assert(childIndex >= 0);
            if (childIndex > 0){
                Bnode* firstNode = current;
                while (Bnode_inner* innerNode = dynamic_cast<Bnode_inner*>(firstNode))
                    firstNode = innerNode -> getChild(0);
                Bnode_leaf* firstLeafNode = dynamic_cast<Bnode_leaf*>(firstNode);
                assert(firstLeafNode && firstLeafNode -> getNumValues() > 0);
                parent -> replace_value(firstLeafNode -> get(0), childIndex - 1);
                return;
            }
            current = parent;
        }
    };

    //If the leaf is the root or meet the LEAF_ORDER, no rebalancing is needed
    if (leafNode == root)
        return true;
    if (leafNode -> getNumValues() >= LEAF_ORDER){
        return true;
    }

    //Redistribute with an adjacent leaf node
    Bnode_leaf* rightLeafNode = leafNode -> next;
    Bnode_leaf* leftLeafNode = leafNode -> prev;
    if (rightLeafNode && rightLeafNode -> getNumValues() > LEAF_ORDER){
        leafNode -> redistribute(rightLeafNode);
        refresh(rightLeafNode);
        return true;
    }
    if (leftLeafNode && leftLeafNode -> getNumValues() > LEAF_ORDER){
        leftLeafNode -> redistribute(leafNode);
        refresh(leafNode);
        return true;
    }

    //Merge with an adjacent leaf node if redistribution is not possible
    Bnode_leaf* left = leafNode;
    Bnode_leaf* right = rightLeafNode;
    if (!right){
        left = leftLeafNode;
        right = leafNode;
    }
    assert(left && right);
    Bnode_inner* parentNode = right -> parent;
    int deleteIndex = parentNode -> find_child(right);
    assert(deleteIndex >= 0);

    //Merge the leaves
    //If the right leaf is empty, reconnect neighboring leaf nodes
    if (right -> getNumValues() > 0){
        left -> merge(right);
    } else{
        left -> next = right -> next;
        if (left ->next)
            left -> next -> prev = left;
    }

    //Remove the child pointer and the separator from the parent
    parentNode -> remove_child(deleteIndex);
    parentNode -> remove_value(deleteIndex == 0 ? 0 : deleteIndex - 1);
    delete right;
    if (deleteIndex == 0)
        refresh(parentNode);

    //Check if removing the child caused underflow in the parent
    Bnode_inner* current = parentNode;
    while (current){
        if (current == root){
            //If the inner root is empty, replace it with the child
            if (current -> getNumValues() == 0){
                root = current -> getChild(0);
                root -> parent = nullptr;
                current -> clear();
                delete current;
            }
            break;
        }

        if (current -> getNumValues() >= INNER_ORDER)
            break;

        //Find neighboring inner nodes with the same parent
        Bnode_inner* grandParentNode = current->parent;
        int childIndex = grandParentNode -> find_child(current);
        assert(childIndex >= 0);
        Bnode_inner* rightSiblingNode = nullptr;
        Bnode_inner* leftSiblingNode = nullptr;
        if (childIndex + 1 < grandParentNode -> getNumChildren())
            rightSiblingNode = dynamic_cast<Bnode_inner*>(grandParentNode -> getChild(childIndex + 1));
        if (childIndex > 0)
            leftSiblingNode = dynamic_cast<Bnode_inner*>(grandParentNode -> getChild(childIndex - 1));

        //Redistribute with inner siblings
        if (rightSiblingNode && rightSiblingNode -> getNumValues() > INNER_ORDER){
            current -> redistribute(rightSiblingNode, childIndex);
            break;
        }
        if (leftSiblingNode && leftSiblingNode -> getNumValues() > INNER_ORDER){
            leftSiblingNode -> redistribute(current, childIndex - 1);
            break;
        }

        //If we cannot redistribute, merge inner nodes instead
        if (rightSiblingNode){
            current -> merge(rightSiblingNode, childIndex);
            grandParentNode -> remove_child(childIndex + 1);
            grandParentNode -> remove_value(childIndex);
            delete rightSiblingNode;
        } else{
            assert(leftSiblingNode);
            if (current -> getNumValues() > 0){
                leftSiblingNode -> merge(current, childIndex - 1);
            } else{
                //If the inner node has no values, merge it with its left sibling
                leftSiblingNode -> insert(grandParentNode -> get(childIndex - 1));
                for (int i = 0; i < current -> getNumChildren(); ++i){
                    Bnode* childNode = current -> getChild(i);
                    leftSiblingNode -> insert(childNode, leftSiblingNode -> getNumChildren());
                    childNode -> parent = leftSiblingNode;
                }
                current -> clear();
            }
            grandParentNode -> remove_child(childIndex);
            grandParentNode -> remove_value(childIndex - 1);
            delete current;
        }
        current = grandParentNode;
    }
    return true;
}

vector<Data*> Btree::search_range(VALUETYPE begin, VALUETYPE end) {
    vector<Data*> result;
    if (begin > end)
        return result;

    //Find the starting leaf at the beginning of the range
    Bnode* node = root;
    while (Bnode_inner* innerNode = dynamic_cast<Bnode_inner*>(node))
        node = innerNode -> getChild(innerNode -> find_value_gt(begin));
    Bnode_leaf* leafNode = dynamic_cast<Bnode_leaf*>(node);

    //Traverse the leaf nodes and collect the values within the range
    while (leafNode){
        for (int i = 0; i < leafNode -> getNumValues(); ++i){
            if (leafNode -> get(i) > end)
                return result;
            if (leafNode -> get(i) >= begin)
                result.push_back(leafNode -> getData(i));
        }
        leafNode = leafNode -> next;
    }

    return result;
}

//
// Given code
//
Data* Btree::search(VALUETYPE value) {
    assert(root);
    Bnode* current = root;

    // Have not reached a leaf node yet
    Bnode_inner* inner;
    // A dynamic cast <T> will return a nullptr if the given input is polymorphically a T
    //                    will return a upcasted pointer to a T* if given input is polymorphically a T
    while (inner = dynamic_cast<Bnode_inner*>(current)) {
        int find_index = inner->find_value_gt(value);
        current = inner->getChild(find_index);
    }

    // Found a leaf node
    Bnode_leaf* leaf = dynamic_cast<Bnode_leaf*>(current);
    assert(leaf);
    for (int i = 0; i < leaf->getNumValues(); ++i) {
        if (leaf->get(i) > value)    return nullptr; // passed the possible location
        if (leaf->get(i) == value)   return leaf->getData(i);
    }

    // reached past the possible values - not here
    return nullptr;
}

