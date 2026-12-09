#include <QCoreApplication>
#include <QHash>
#include <QSet>
#include <QTextStream>

#include "treecontroller.h"

namespace {
QVariantMap treeById(const TreeController& controller, int id) {
    for (const QVariant& value : controller.trees()) {
        if (value.toMap().value("id").toInt() == id) {
            return value.toMap();
        }
    }
    return {};
}

bool hasKey(const QVariantMap& tree, const QString& key) {
    return tree.value("keys").toStringList().contains(key) || [&] {
        for (const QVariant& value : tree.value("keys").toList()) {
            if (value.toString() == key) {
                return true;
            }
        }
        return false;
    }();
}

bool treapHeap(const TreeController& controller, int treeId) {
    QHash<int, QVariantMap> nodes;
    for (const QVariant& value : controller.nodes()) {
        const QVariantMap node = value.toMap();
        if (node.value("treeId").toInt() == treeId) {
            nodes.insert(node.value("nodeId").toInt(), node);
        }
    }
    for (const QVariant& value : controller.edges()) {
        const QVariantMap edge = value.toMap();
        if (edge.value("treeId").toInt() != treeId) {
            continue;
        }
        const auto parent = nodes.value(edge.value("parentId").toInt());
        const auto child = nodes.value(edge.value("childId").toInt());
        if (parent.value("priority").toInt() < child.value("priority").toInt()) {
            return false;
        }
    }
    return true;
}

void require(bool condition, const QString& message) {
    if (!condition) {
        QTextStream(stderr) << "FAIL: " << message << '\n';
        std::exit(1);
    }
    QTextStream(stdout) << "PASS: " << message << '\n';
}
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    {
        TreeController splay;
        splay.createTree("Splay");
        const int id = splay.trees().last().toMap().value("id").toInt();
        for (const char* key : {"100", "0", "90", "200", "-999999999999999999999999999999"}) {
            splay.add(id, key);
            splay.finish();
        }
        const auto checkMissing = [&](const QString& missing, const QString& expected) {
            const QVariantList keys = treeById(splay, id).value("keys").toList();
            splay.remove(id, missing);
            splay.finish();
            QSet<int> children;
            for (const QVariant& edge : splay.edges()) {
                children.insert(edge.toMap().value("childId").toInt());
            }
            QString root;
            for (const QVariant& value : splay.nodes()) {
                const QVariantMap node = value.toMap();
                if (!children.contains(node.value("nodeId").toInt())) root = node.value("key").toString();
            }
            require(root == expected && treeById(splay, id).value("keys").toList() == keys,
                    "Missing Splay delete promotes closest key and preserves keys");
        };
        checkMissing("80", "90");
        checkMissing("95", "90");
        checkMissing("-999999999999999999999999999998", "-999999999999999999999999999999");
        checkMissing("999999999999999999999999999999", "200");
    }
    TreeController controller;
    controller.createTree("RB");
    const int rb = controller.trees().last().toMap().value("id").toInt();
    for (const char* key :
         {"41", "38", "31", "12", "19", "8", "5", "50", "60", "1", "7", "14", "23", "29", "35"}) {
        controller.add(rb, key);
        controller.finish();
    }
    require(controller.stepCount() > 2, "RB insertion exposes manual frames");
    const auto rbTree = treeById(controller, rb);
    require(!rbTree.isEmpty() && controller.nodes().size() == 15,
            "RB insertion preserves all keys");
    controller.deleteTree(rb);

    controller.createTree("AVL");
    const int avl = controller.trees().last().toMap().value("id").toInt();
    for (int key = 1; key <= 64; ++key) {
        controller.add(avl, QString::number(key * 17));
        controller.finish();
    }
    controller.balance(avl);
    require(controller.stepCount() > 10, "AVL balance exposes inspection frames");
    controller.finish();
    int avlNodes = 0;
    int avlEdges = 0;
    for (const QVariant& value : controller.nodes()) {
        if (value.toMap().value("treeId").toInt() == avl) {
            ++avlNodes;
        }
    }
    for (const QVariant& value : controller.edges()) {
        if (value.toMap().value("treeId").toInt() == avl) {
            ++avlEdges;
        }
    }
    require(avlNodes == 64 && avlEdges == 63, "AVL remains connected after balancing");
    bool hasVisibleGeometry = true;
    for (const QVariant& value : controller.edges()) {
        const QVariantMap edge = value.toMap();
        if (edge.value("treeId").toInt() != avl) {
            continue;
        }
        const double dx = edge.value("x2").toDouble() - edge.value("x1").toDouble();
        const double dy = edge.value("y2").toDouble() - edge.value("y1").toDouble();
        hasVisibleGeometry = hasVisibleGeometry && (dx * dx + dy * dy > 1.0);
    }
    require(hasVisibleGeometry, "AVL edges have usable geometry");
    QHash<int, QVariantMap> avlVisualNodes;
    QHash<int, QVector<int>> avlChildren;
    for (const QVariant& value : controller.nodes()) {
        const QVariantMap node = value.toMap();
        if (node.value("treeId").toInt() == avl) {
            avlVisualNodes.insert(node.value("nodeId").toInt(), node);
        }
    }
    for (const QVariant& value : controller.edges()) {
        const QVariantMap edge = value.toMap();
        if (edge.value("treeId").toInt() == avl) {
            avlChildren[edge.value("parentId").toInt()].append(edge.value("childId").toInt());
        }
    }
    bool centeredParents = true;
    for (auto iterator = avlChildren.cbegin(); iterator != avlChildren.cend(); ++iterator) {
        if (iterator.value().size() != 2) {
            continue;
        }
        const double parentX = avlVisualNodes.value(iterator.key()).value("x").toDouble();
        const double leftX = avlVisualNodes.value(iterator.value().at(0)).value("x").toDouble();
        const double rightX = avlVisualNodes.value(iterator.value().at(1)).value("x").toDouble();
        centeredParents = centeredParents && parentX > std::min(leftX, rightX) &&
                          parentX < std::max(leftX, rightX);
    }
    require(centeredParents, "AVL parents are positioned between their children");
    controller.deleteTree(avl);

    controller.createTree("AVL");
    const int rotatingAvl = controller.trees().last().toMap().value("id").toInt();
    for (const char* key : {"30", "20", "10"}) {
        controller.add(rotatingAvl, key);
        controller.finish();
    }
    controller.rotate(rotatingAvl, "30", "right");
    controller.finish();
    require(controller.nodes().size() == 3 && controller.edges().size() == 2,
            "AVL rotation keeps canvas tree connected");
    controller.deleteTree(rotatingAvl);

    controller.createTree("B-tree", 3);
    const int btree = controller.trees().last().toMap().value("id").toInt();
    for (const char* key :
         {"40", "20", "60", "10", "30", "50", "70", "5", "15", "25", "35", "65"}) {
        controller.add(btree, key);
        controller.finish();
    }
    require(controller.nodes().size() < 12, "B-tree groups keys into pages");
    require(treeById(controller, btree).value("keys").toList().size() == 12,
            "B-tree keeps sorted key set");
    controller.remove(btree, "30");
    controller.finish();
    require(treeById(controller, btree).value("keys").toList().size() == 11,
            "B-tree deletion updates pages");
    controller.deleteTree(btree);

    controller.createTree("Treap");
    const int treap = controller.trees().last().toMap().value("id").toInt();
    for (const char* key : {"10", "20", "30", "40", "50", "60"}) {
        controller.add(treap, key);
        controller.finish();
    }
    require(treapHeap(controller, treap), "Treap insertion preserves heap invariant");
    controller.split(treap, "40");
    bool sawSplitCompare = false;
    while (controller.step() < controller.stepCount() - 1) {
        controller.next();
        sawSplitCompare =
            sawSplitCompare || controller.frameLabel().contains(QStringLiteral("сравнение"));
    }
    require(sawSplitCompare && controller.stepCount() >= 3,
            "Treap split exposes comparison and final separation frames");
    controller.finish();
    const int right = controller.trees().last().toMap().value("id").toInt();
    require(treeById(controller, treap).value("keys").toList().size() == 3 &&
                treeById(controller, right).value("keys").toList().size() == 3,
            "Treap split creates two partitions");
    require(treapHeap(controller, treap) && treapHeap(controller, right),
            "Treap split preserves heap invariant");
    controller.merge(treap, right);
    bool sawMergeCompare = false;
    while (controller.step() < controller.stepCount() - 1) {
        controller.next();
        sawMergeCompare = sawMergeCompare ||
                          controller.frameLabel().contains(QStringLiteral("сравнение приоритетов"));
    }
    require(sawMergeCompare && controller.stepCount() >= 3,
            "Treap merge exposes priority and rewire frames");
    controller.finish();
    require(controller.trees().size() == 1 && treapHeap(controller, treap),
            "Treap merge restores one valid heap");

    controller.createTree("Treap");
    const int repeatedTreap = controller.trees().last().toMap().value("id").toInt();
    for (int key = 1; key <= 20; ++key) {
        controller.add(repeatedTreap, QString::number(key));
        controller.finish();
    }
    controller.split(repeatedTreap, "10");
    controller.finish();
    const int repeatedRight = controller.trees().last().toMap().value("id").toInt();
    controller.split(repeatedRight, "15");
    controller.finish();
    const int repeatedTail = controller.trees().last().toMap().value("id").toInt();
    require(treeById(controller, repeatedTreap).value("keys").toList().size() == 9 &&
                treeById(controller, repeatedRight).value("keys").toList().size() == 5 &&
                treeById(controller, repeatedTail).value("keys").toList().size() == 6,
            "Treap repeated split keeps all partitions");
    controller.merge(repeatedRight, repeatedTail);
    controller.finish();
    controller.merge(repeatedTreap, repeatedRight);
    controller.finish();
    require(controller.trees().size() == 2 && treapHeap(controller, repeatedTreap) &&
                treapHeap(controller, repeatedRight),
            "Treap repeated split and merge restore valid heaps");

    controller.createTree("AVL");
    const int conversionSource = controller.trees().last().toMap().value("id").toInt();
    for (int key = 1; key <= 127; ++key) {
        controller.add(conversionSource, QString::number(key * 3));
        controller.finish();
    }
    const auto sourceKeys = treeById(controller, conversionSource).value("keys").toList();
    controller.convert(conversionSource, "Splay");
    controller.finish();
    const int convertedSplay = controller.trees().last().toMap().value("id").toInt();
    require(treeById(controller, convertedSplay).value("keys").toList() == sourceKeys,
            "Large AVL to Splay conversion preserves keys");
    controller.convert(conversionSource, "B-tree", 4);
    controller.finish();
    const int convertedBTree = controller.trees().last().toMap().value("id").toInt();
    require(treeById(controller, convertedBTree).value("keys").toList() == sourceKeys &&
                treeById(controller, convertedBTree).value("degree").toInt() == 4,
            "AVL to B-tree conversion preserves keys and degree");
    QTextStream(stdout) << "All controller smoke checks passed\n";
    return 0;
}
