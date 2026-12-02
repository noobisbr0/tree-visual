#include "treecontroller.h"

#include <QRandomGenerator>
#include <QRegularExpression>
#include <QSet>
#include <QtMath>
#include <algorithm>
#include <functional>
#include <limits>

TreeController::TreeController(QObject* parent) : QObject(parent) {
    connect(&m_timer, &QTimer::timeout, this, &TreeController::tick);
}

QString TreeController::frameLabel() const {
    if (m_step < 0 || m_step >= m_frames.size()) {
        return m_message;
    }
    const QString label = m_frames.at(m_step).data.value(QStringLiteral("label")).toString();
    return label.isEmpty() ? m_message : label;
}

int TreeController::frameDuration() const {
    if (m_step < 0 || m_step >= m_frames.size()) {
        return 980;
    }
    return m_frames.at(m_step).data.value(QStringLiteral("duration"), 980).toInt();
}

int TreeController::frameDelay() const {
    if (m_step < 0 || m_step >= m_frames.size()) {
        return 0;
    }
    return m_frames.at(m_step).data.value(QStringLiteral("delay"), 0).toInt();
}

QString TreeController::normalizeKey(QString key) {
    key = key.trimmed();
    if (key.isEmpty()) {
        return {};
    }

    bool negative = key.startsWith('-');
    if (negative || key.startsWith('+')) {
        key.remove(0, 1);
    }
    if (key.isEmpty()) {
        return {};
    }
    for (const QChar character : key) {
        if (!character.isDigit()) {
            return {};
        }
    }

    int first = 0;
    while (first + 1 < key.size() && key[first] == QChar('0')) {
        ++first;
    }
    key = key.mid(first);
    return negative && key != QStringLiteral("0") ? QStringLiteral("-") + key : key;
}

int TreeController::compareKeys(const QString& left, const QString& right) {
    const QString a = normalizeKey(left);
    const QString b = normalizeKey(right);
    const bool negativeA = a.startsWith('-');
    const bool negativeB = b.startsWith('-');
    if (negativeA != negativeB) {
        return negativeA ? -1 : 1;
    }

    const QString digitsA = negativeA ? a.mid(1) : a;
    const QString digitsB = negativeB ? b.mid(1) : b;
    int result = 0;
    if (digitsA.size() != digitsB.size()) {
        result = digitsA.size() < digitsB.size() ? -1 : 1;
    } else if (digitsA != digitsB) {
        result = digitsA < digitsB ? -1 : 1;
    }
    return negativeA ? -result : result;
}

bool TreeController::isValidTreeType(const QString& type) {
    return type == QStringLiteral("AVL") || type == QStringLiteral("RB") ||
           type == QStringLiteral("Treap") || type == QStringLiteral("B-tree") ||
           type == QStringLiteral("Splay");
}

void TreeController::setSpeed(double value) {
    value = std::clamp(value, 0.1, 10.0);
    if (qFuzzyCompare(value, m_speed)) {
        return;
    }
    m_speed = value;
    emit speedChanged();
    if (m_playing) {
        m_timer.start(std::max(1, qRound(m_frameDelay / m_speed)));
    }
}

int TreeController::treeIndex(int id) const {
    for (int index = 0; index < m_treeStates.size(); ++index) {
        if (m_treeStates[index].id == id) {
            return index;
        }
    }
    return -1;
}

TreeController::TreeState* TreeController::treeForId(int id) {
    const int index = treeIndex(id);
    return index < 0 ? nullptr : &m_treeStates[index];
}

const TreeController::TreeState* TreeController::treeForId(int id) const {
    const int index = treeIndex(id);
    return index < 0 ? nullptr : &m_treeStates[index];
}

QVector<QString> TreeController::keysOf(const TreeState& tree) {
    if (tree.type == QStringLiteral("B-tree")) {
        QStringList keys;
        for (const Page& page : tree.pages) {
            keys.append(page.keys);
        }
        std::sort(keys.begin(), keys.end(),
                  [](const QString& a, const QString& b) { return compareKeys(a, b) < 0; });
        return keys;
    }
    QVector<int> order;
    collectInOrder(tree, tree.root, order);
    QVector<QString> result;
    result.reserve(order.size());
    for (const int id : order) {
        result.push_back(tree.nodes.value(id).key);
    }
    return result;
}

QVariantList TreeController::keysVariant(const TreeState& tree) {
    QVariantList result;
    for (const QString& key : keysOf(tree)) {
        result.push_back(key);
    }
    return result;
}

void TreeController::refreshTreesVariant() {
    m_trees.clear();
    for (const TreeState& tree : m_treeStates) {
        QVariantMap value;
        value[QStringLiteral("id")] = tree.id;
        value[QStringLiteral("type")] = tree.type;
        value[QStringLiteral("degree")] = tree.degree;
        value[QStringLiteral("keys")] = keysVariant(tree);
        value[QStringLiteral("x")] = tree.position.x();
        value[QStringLiteral("y")] = tree.position.y();
        m_trees.push_back(value);
    }
}

void TreeController::setMessage(const QString& message) {
    m_message = message;
    emit frameChanged();
}

int TreeController::insertBalanced(TreeState& tree, const QString& key) {
    if (tree.type == QStringLiteral("B-tree")) {
        return insertPageKey(tree, key);
    }
    if (tree.type == QStringLiteral("AVL")) {
        return insertAvlBalanced(tree, key);
    }
    const int id = insertNode(tree, key);
    if (tree.type == QStringLiteral("RB")) {
        fixRbInsert(tree, id);
    }
    return id;
}

void TreeController::settleCurrentAnimation() {
    if (!m_frames.isEmpty() && m_step < m_frames.size() - 1) {
        finish();
    } else {
        pause();
    }
    if (m_operationPrimaryTreeId != 0 || m_operationSecondaryTreeId != 0) {
        m_operationPrimaryTreeId = 0;
        m_operationSecondaryTreeId = 0;
        emit operationTreesChanged();
    }
}

void TreeController::createTree(const QString& requestedType, int degree) {
    const QString type = isValidTreeType(requestedType) ? requestedType : QStringLiteral("AVL");
    settleCurrentAnimation();
    m_frames.clear();
    m_step = 0;
    m_message.clear();
    m_operation.clear();
    m_splitPivot.clear();
    m_operationPrimaryTreeId = 0;
    m_operationSecondaryTreeId = 0;
    emit operationTreesChanged();

    TreeState tree;
    tree.id = m_nextTreeId++;
    tree.type = type;
    tree.degree = std::clamp(degree, 2, 8);
    tree.position =
        QPointF(80 + (m_treeStates.size() % 3) * 380, 80 + (m_treeStates.size() / 3) * 280);
    m_treeStates.push_back(tree);
    refreshTreesVariant();
    emit treesChanged();
    rebuild();
}

void TreeController::deleteTree(int id) {
    const int index = treeIndex(id);
    if (index < 0) {
        return;
    }
    settleCurrentAnimation();
    m_treeStates.removeAt(index);
    m_frames.clear();
    m_step = 0;
    m_message.clear();
    m_operation.clear();
    m_splitPivot.clear();
    m_operationPrimaryTreeId = 0;
    m_operationSecondaryTreeId = 0;
    emit operationTreesChanged();
    refreshTreesVariant();
    emit treesChanged();
    rebuild();
}
