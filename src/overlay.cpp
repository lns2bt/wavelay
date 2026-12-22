#include "overlay.h"

#include <LayerShellQt/Window>
#include <QGuiApplication>
#include <QScreen>

#include "backend.h"

using Layer = LayerShellQt::Window;

Overlay::Overlay(QQuickWindow *window, Backend *backend, QObject *parent)
    : QObject(parent), m_window(window), m_backend(backend) {
    Layer *layer = Layer::get(window);
    layer->setScope("wavelay");
    layer->setLayer(Layer::LayerOverlay);
    layer->setAnchors(Layer::Anchors(Layer::AnchorTop | Layer::AnchorBottom | Layer::AnchorLeft | Layer::AnchorRight));
    layer->setExclusiveZone(-1); // Under and over the bar, rather than beside it.
    layer->setActivateOnShow(false);
    // Unplugging the projector takes the surface away, not the app.
    layer->setCloseOnDismissed(false);

    connect(backend, &Backend::editingChanged, this, &Overlay::applyEditing);
    connect(backend, &Backend::nextScreenRequested, this, &Overlay::nextScreen);
    connect(qGuiApp, &QGuiApplication::screenAdded, this, [this](QScreen *screen) {
        if (screen->name() == m_backend->screenName() || !m_window->isVisible())
            moveTo(screen);
    });
    connect(qGuiApp, &QGuiApplication::screenRemoved, this, [this](QScreen *gone) {
        // Without saving it: when the screen comes back, so does the overlay.
        if (m_window->screen() != gone && m_window->isVisible())
            return;
        for (QScreen *screen : QGuiApplication::screens()) {
            if (screen != gone && !screen->name().isEmpty()) {
                moveTo(screen);
                return;
            }
        }
    });
}

QScreen *Overlay::wantedScreen() const {
    for (QScreen *screen : QGuiApplication::screens())
        if (screen->name() == m_backend->screenName())
            return screen;
    return nullptr;
}

void Overlay::show() {
    applyEditing();
    if (QScreen *screen = wantedScreen()) {
        moveTo(screen);
    } else {
        // Never placed before: wherever the user is.
        Layer::get(m_window)->setWantsToBeOnActiveScreen(true);
        m_window->show();
    }
}

void Overlay::moveTo(QScreen *screen) {
    // A layer surface can't change screens, so it goes and comes back.
    m_window->hide();
    m_window->destroy();
    m_window->setScreen(screen);
    Layer::get(m_window)->setScreen(screen);
    m_window->setGeometry(screen->geometry());
    applyEditing();
    m_window->show();
}

void Overlay::nextScreen() {
    const QList<QScreen *> screens = QGuiApplication::screens();
    if (screens.size() < 2)
        return;
    QScreen *next = screens.at((screens.indexOf(m_window->screen()) + 1) % screens.size());
    m_backend->setScreenName(next->name());
    moveTo(next);
}

void Overlay::applyEditing() {
    m_window->setFlag(Qt::WindowTransparentForInput, !m_backend->editing());
    Layer::get(m_window)->setKeyboardInteractivity(m_backend->editing() ? Layer::KeyboardInteractivityExclusive
                                                                        : Layer::KeyboardInteractivityNone);
    // Layer-shell state only takes effect with the next frame, and an overlay
    // waiting in silence draws none by itself.
    m_window->requestUpdate();
}
