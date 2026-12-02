#include "treecontroller.h"

void TreeController::rebuild() {
    QVariantMap frame;
    if (m_step >= 0 && m_step < m_frames.size()) {
        frame = m_frames[m_step].data;
    } else {
        frame = stableSnapshot(m_treeStates);
    }
    m_nodes = frame.value(QStringLiteral("nodes")).toList();
    m_edges = frame.value(QStringLiteral("edges")).toList();
    m_operation = frame.value(QStringLiteral("operation")).toString();
    m_splitPivot = frame.value(QStringLiteral("pivot")).toString();
    emit frameChanged();
}

void TreeController::appendSearchFrames(QVector<QVariantMap>& frames,
                                        const QVector<TreeState>& trees, int treeId,
                                        const QString& key, const QString& operation) const {
    const TreeState* tree = nullptr;
    for (const TreeState& candidate : trees) {
        if (candidate.id == treeId) {
            tree = &candidate;
            break;
        }
    }
    if (!tree) {
        return;
    }

    int current = tree->root;
    while (current >= 0 && tree->nodes.contains(current)) {
        SnapshotOptions options;
        options.operation = operation;
        options.searching.insert(current);
        frames.push_back(snapshot(trees, options));
        const int comparison = compareKeys(key, tree->nodes.value(current).key);
        if (comparison == 0) {
            break;
        }
        current =
            comparison < 0 ? tree->nodes.value(current).left : tree->nodes.value(current).right;
    }
}

void TreeController::appendFinalFrame(QVector<QVariantMap>& frames, const QVector<TreeState>& trees,
                                      const QString& operation, const QString& pivot) const {
    SnapshotOptions options;
    options.operation = QStringLiteral("complete");
    options.pivot = pivot;
    frames.push_back(snapshot(trees, options));
}

