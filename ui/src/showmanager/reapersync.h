/*
  Q Light Controller Plus
  reapersync.h

  Reaper transport follower: receives the transport state and the playhead
  position of REAPER through its OSC control surface (UDP) and turns it into
  simple Qt signals. It never touches the DMX engine by itself: the owner
  (ShowManager) decides what to do with the signals, on the GUI thread.

  Licensed under the Apache License, Version 2.0 (the "License");
  you may not use this file except in compliance with the License.
  You may obtain a copy of the License at

      http://www.apache.org/licenses/LICENSE-2.0.txt

  Unless required by applicable law or agreed to in writing, software
  distributed under the License is distributed on an "AS IS" BASIS,
  WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
  See the License for the specific language governing permissions and
  limitations under the License.
*/

#ifndef REAPERSYNC_H
#define REAPERSYNC_H

#include <QObject>
#include <QByteArray>

class QUdpSocket;

class ReaperSync : public QObject
{
    Q_OBJECT

public:
    explicit ReaperSync(QObject *parent = nullptr);
    ~ReaperSync();

    /** Start listening on the given UDP port. Returns false if the port
     *  can't be bound (already in use...). Safe to call when already active
     *  (rebinds). */
    bool start(quint16 port);

    /** Stop listening and forget the transport state */
    void stop();

    bool isActive() const;
    quint16 port() const;

    /** True if REAPER reported "playing" and we have not seen a stop since */
    bool isPlaying() const;

    /** Parse one OSC packet (message or bundle). Public for testing. */
    void handlePacket(const QByteArray &data, int depth = 0);

signals:
    /** REAPER started playing; ms is the last known playhead position */
    void transportPlay(quint32 ms);

    /** REAPER stopped or paused */
    void transportStop();

    /** Playhead position update, in milliseconds */
    void position(quint32 ms);

private slots:
    void slotReadyRead();

private:
    void handleMessage(const QString &address, const QByteArray &typeTags,
                       const QList<double> &args);

private:
    QUdpSocket *m_socket;
    bool m_playing;
    quint32 m_lastMs;
};

#endif
