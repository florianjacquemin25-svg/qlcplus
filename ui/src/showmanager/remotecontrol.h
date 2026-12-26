/*
  Q Light Controller Plus
  remotecontrol.h

  Remote control by OSC/UDP (Stream Deck, Companion, any OSC sender).
  Listens on the loopback interface only, parses a small set of
  /qlc/... commands and runs them on the GUI thread. It never touches the
  DMX engine by itself: it calls the same functions as the menus/buttons.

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

#ifndef REMOTECONTROL_H
#define REMOTECONTROL_H

#include <QObject>
#include <QByteArray>
#include <QHostAddress>
#include <QList>

class QUdpSocket;
class SceneEditor;

class RemoteControl : public QObject
{
    Q_OBJECT

public:
    explicit RemoteControl(QObject *parent = nullptr);
    ~RemoteControl();

    /** Listen on 127.0.0.1:port. Returns false if the port can't be bound. */
    bool start(quint16 port);
    void stop();
    bool isActive() const;
    quint16 port() const;

    /** Parse one OSC packet (message or bundle). Public for testing.
     *  'from'/'fromPort' receive the replies (ping/status). */
    void handlePacket(const QByteArray &data, const QHostAddress &from = QHostAddress(),
                      quint16 fromPort = 0, int depth = 0);

private slots:
    void slotReadyRead();

private:
    void handleMessage(const QString &address, const QList<double> &args,
                       const QHostAddress &from, quint16 fromPort);

    void runCommand(const QString &cmd, const QList<double> &args);

    /** The visible Scene editor, if any */
    SceneEditor *sceneEditor() const;

    void reply(const QHostAddress &to, quint16 port, const QByteArray &address,
               const QList<qint32> &values);
    void replyString(const QHostAddress &to, quint16 port, const QByteArray &address,
                     const QByteArray &text);

private:
    QUdpSocket *m_socket;
};

#endif
