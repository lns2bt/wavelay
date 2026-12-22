#pragma once

#include <QObject>
#include <QPointer>
#include <QQuickWindow>

class Backend;

// Puts the window on the layer above everything else, fullscreen windows
// included, over a whole screen. Outside of editing it takes no clicks and no
// keys, so what's below works as if the overlay weren't there.
class Overlay : public QObject {
    Q_OBJECT

public:
    Overlay(QQuickWindow *window, Backend *backend, QObject *parent = nullptr);
    void show();

private:
    void applyEditing();
    void moveTo(QScreen *screen);
    void nextScreen();
    QScreen *wantedScreen() const;

    QPointer<QQuickWindow> m_window;
    Backend *m_backend;
};
