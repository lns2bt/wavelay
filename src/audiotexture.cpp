#include "audiotexture.h"

#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QQuickWindow>
#include <QRunnable>
#include <QSGTexture>
#include <QSGTextureProvider>
#include <memory>

// Uploads with plain OpenGL. Qt's own way to a floating-point texture, QRhi, is
// private API that ties a binary to one Qt release, and this app is built from
// source and then lives through many system updates.
class AudioTextureProvider : public QSGTextureProvider {
public:
    explicit AudioTextureProvider(bool history)
        : m_size(history ? QSize(Backend::HistoryBands, Backend::HistoryRows) : QSize(Analyzer::Points, 2)),
          m_channels(history ? 1 : 4) {}

    // Deleted on the render thread, with the context current.
    ~AudioTextureProvider() override {
        m_texture.reset();
        if (auto *context = QOpenGLContext::currentContext(); context && m_id)
            context->functions()->glDeleteTextures(1, &m_id);
    }

    // Null with the software renderer, which has no shaders to use it either.
    QSGTexture *texture() const override { return m_texture.get(); }

    // Rows wrap around, as the history does.
    void upload(QQuickWindow *window, int first, int count, const std::vector<qfloat16> &pixels) {
        auto *context = QOpenGLContext::currentContext();
        if (!context)
            return;
        auto *gl = context->functions();
        const GLenum format = m_channels == 1 ? GL_RED : GL_RGBA;
        const bool create = !m_id;
        if (create) {
            gl->glGenTextures(1, &m_id);
            first = 0;
            count = m_size.height();
        }
        gl->glBindTexture(GL_TEXTURE_2D, m_id);
        gl->glPixelStorei(GL_UNPACK_ALIGNMENT, 2);
        if (create)
            gl->glTexImage2D(GL_TEXTURE_2D, 0, m_channels == 1 ? GL_R16F : GL_RGBA16F, m_size.width(), m_size.height(), 0,
                             format, GL_HALF_FLOAT, nullptr);
        while (count > 0) {
            const int rows = std::min(count, m_size.height() - first);
            gl->glTexSubImage2D(GL_TEXTURE_2D, 0, 0, first, m_size.width(), rows, format, GL_HALF_FLOAT,
                                pixels.data() + size_t(first) * m_size.width() * m_channels);
            first = 0;
            count -= rows;
        }
        gl->glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        gl->glBindTexture(GL_TEXTURE_2D, 0);
        if (create) {
            m_texture.reset(QNativeInterface::QSGOpenGLTexture::fromNative(m_id, window, m_size,
                                                                           QQuickWindow::TextureHasAlphaChannel));
            m_texture->setFiltering(QSGTexture::Linear);
            m_texture->setHorizontalWrapMode(QSGTexture::ClampToEdge);
            m_texture->setVerticalWrapMode(QSGTexture::Repeat);
        }
    }

    quint64 shown = 0; // How many history rows have been taken over.

private:
    QSize m_size;
    int m_channels;
    GLuint m_id = 0;
    std::unique_ptr<QSGTexture> m_texture;
};

AudioTexture::AudioTexture(QQuickItem *parent) : QQuickItem(parent) { setFlag(ItemHasContents); }

AudioTexture::~AudioTexture() {
    // Normally gone through releaseResources(); this is for a window that never rendered.
    if (m_provider && !window())
        m_provider->deleteLater();
}

void AudioTexture::setBackend(Backend *backend) {
    if (m_backend == backend)
        return;
    if (m_backend)
        disconnect(m_backend, nullptr, this, nullptr);
    m_backend = backend;
    if (backend)
        connect(backend, &Backend::analyzed, this, &QQuickItem::update);
    emit backendChanged();
    update();
}

QSGTextureProvider *AudioTexture::textureProvider() const {
    if (!m_provider)
        m_provider = new AudioTextureProvider(m_history);
    return m_provider;
}

// Runs while the GUI thread waits, so reading the backend is safe, and with the
// OpenGL context current.
QSGNode *AudioTexture::updatePaintNode(QSGNode *, UpdatePaintNodeData *) {
    textureProvider();
    if (m_backend) {
        if (m_history) {
            const quint64 total = m_backend->historyCount();
            const int fresh = int(std::min<quint64>(total - m_provider->shown, Backend::HistoryRows));
            if (fresh > 0)
                m_provider->upload(window(), int((total - fresh) % Backend::HistoryRows), fresh, m_backend->historyPixels());
            m_provider->shown = total;
        } else {
            m_provider->upload(window(), 0, 2, m_backend->livePixels());
        }
        emit m_provider->textureChanged();
    }
    return nullptr;
}

void AudioTexture::releaseResources() {
    if (!m_provider)
        return;
    class Cleanup : public QRunnable {
    public:
        explicit Cleanup(AudioTextureProvider *provider) : m_provider(provider) {}
        void run() override { m_provider.reset(); }

    private:
        std::unique_ptr<AudioTextureProvider> m_provider;
    };
    window()->scheduleRenderJob(new Cleanup(m_provider), QQuickWindow::BeforeSynchronizingStage);
    m_provider = nullptr;
}
