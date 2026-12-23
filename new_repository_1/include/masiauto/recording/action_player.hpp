#pragma once

#include "masiauto/core/types.hpp"
#include "masiauto/recording/action_types.hpp"

#include <QObject>

namespace masiauto {

class ActionPlayer : public QObject {
    Q_OBJECT
    Q_PROPERTY(bool playing READ isPlaying NOTIFY playingChanged)

public:
    explicit ActionPlayer(QObject* parent = nullptr);
    ~ActionPlayer() override;

    bool isPlaying() const { return m_playing; }

public slots:
    bool play(const masiauto::RecordedSession& session,
              masiauto::BackendMode mode = BackendMode::ActiveDesktop,
              double speedMultiplier = 1.0);
    void stop();

signals:
    void playingChanged();
    void progress(int currentIndex, int totalEvents);
    void stepLog(const QString& message);
    void finished(bool success);

private:
    bool m_playing = false;
    bool m_stopRequested = false;
};

} // namespace masiauto
