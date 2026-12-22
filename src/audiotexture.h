#pragma once

#include <QPointer>
#include <QQuickItem>
#include <QtQml/qqmlregistration.h>
#include <qfloat16.h>
#include <vector>

#include "backend.h"

class AudioTextureProvider;

// Hands the analysis to the shaders as a texture. "live" is 512 by 2: the
// spectrum now in the first row (left, right, peaks, both) and the waveform in
// the second (left, right, afterglow). "history" is a ring of past spectra,
// one per row, of which only the new rows are uploaded.
class AudioTexture : public QQuickItem {
    Q_OBJECT
    Q_PROPERTY(Backend *backend MEMBER m_backend WRITE setBackend NOTIFY backendChanged)
    Q_PROPERTY(bool history MEMBER m_history NOTIFY historyChanged)

public:
    explicit AudioTexture(QQuickItem *parent = nullptr);
    ~AudioTexture() override;

    void setBackend(Backend *backend);
    bool isTextureProvider() const override { return true; }
    QSGTextureProvider *textureProvider() const override;

signals:
    void backendChanged();
    void historyChanged();

protected:
    QSGNode *updatePaintNode(QSGNode *, UpdatePaintNodeData *) override;
    void releaseResources() override;

private:
    QPointer<Backend> m_backend;
    bool m_history = false;
    // Lives on the render thread.
    mutable AudioTextureProvider *m_provider = nullptr;
};
