/*
  Q Light Controller Plus
  remotecontrol.cpp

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

#include <QApplication>
#include <QWidget>
#include <QUdpSocket>
#include <QTimer>
#include <QtEndian>
#include <QDebug>
#include <cstring>

#include "remotecontrol.h"
#include "showmanager.h"
#include "sceneeditor.h"

#define REMOTE_PREFIX "/qlc/"

RemoteControl::RemoteControl(QObject *parent)
    : QObject(parent)
    , m_socket(NULL)
{
}

RemoteControl::~RemoteControl()
{
    stop();
}

bool RemoteControl::start(quint16 port)
{
    stop();

    QUdpSocket *sock = new QUdpSocket(this);
    // loopback only: nothing from the network can drive the software
    if (sock->bind(QHostAddress::LocalHost, port,
                   QAbstractSocket::DontShareAddress) == false)
    {
        qWarning() << "[RemoteControl] cannot bind UDP port" << port << sock->errorString();
        delete sock;
        return false;
    }
    connect(sock, SIGNAL(readyRead()), this, SLOT(slotReadyRead()));
    m_socket = sock;
    return true;
}

void RemoteControl::stop()
{
    if (m_socket == NULL)
        return;
    m_socket->close();
    delete m_socket;
    m_socket = NULL;
}

bool RemoteControl::isActive() const
{
    return m_socket != NULL;
}

quint16 RemoteControl::port() const
{
    return m_socket != NULL ? m_socket->localPort() : 0;
}

void RemoteControl::slotReadyRead()
{
    // bounded loop: a flood of datagrams can never freeze the GUI
    int budget = 200;
    while (m_socket != NULL && m_socket->hasPendingDatagrams() && budget-- > 0)
    {
        qint64 size = m_socket->pendingDatagramSize();
        if (size <= 0 || size > 4096)
        {
            // discard the datagram
            QByteArray junk;
            junk.resize(4096);
            m_socket->readDatagram(junk.data(), junk.size());
            continue;
        }
        QByteArray data;
        data.resize(int(size));
        QHostAddress from;
        quint16 fromPort = 0;
        qint64 got = m_socket->readDatagram(data.data(), data.size(), &from, &fromPort);
        if (got <= 0)
            continue;
        data.resize(int(got));
        handlePacket(data, from, fromPort);
    }
}

/** Read a 4-byte padded OSC string starting at 'pos'. Advances 'pos'. */
static bool readOscString(const QByteArray &d, int &pos, QByteArray &out)
{
    if (pos < 0 || pos >= d.size())
        return false;
    int end = d.indexOf('\0', pos);
    if (end < 0)
        return false;
    out = d.mid(pos, end - pos);
    int len = end - pos + 1;
    len = (len + 3) & ~3;
    if (pos + len > d.size())
        return false;
    pos += len;
    return true;
}

static void appendOscString(QByteArray &out, const QByteArray &s)
{
    out.append(s);
    out.append('\0');
    while (out.size() % 4)
        out.append('\0');
}

void RemoteControl::handlePacket(const QByteArray &data, const QHostAddress &from,
                                 quint16 fromPort, int depth)
{
    if (data.size() < 4 || depth > 4)
        return;

    if (data.startsWith("#bundle"))
    {
        int pos = 16;
        while (pos + 4 <= data.size())
        {
            qint32 sz = qFromBigEndian<qint32>(reinterpret_cast<const uchar *>(data.constData() + pos));
            pos += 4;
            if (sz <= 0 || pos + sz > data.size())
                return;
            handlePacket(data.mid(pos, sz), from, fromPort, depth + 1);
            pos += sz;
        }
        return;
    }

    if (data.at(0) != '/')
        return;

    int pos = 0;
    QByteArray address, tags;
    if (readOscString(data, pos, address) == false)
        return;

    QList<double> args;
    if (pos < data.size())
    {
        if (readOscString(data, pos, tags) == false || tags.startsWith(',') == false)
            return;

        for (int i = 1; i < tags.size() && i < 16; i++)
        {
            char t = tags.at(i);
            if (t == 'f')
            {
                if (pos + 4 > data.size())
                    return;
                quint32 raw = qFromBigEndian<quint32>(reinterpret_cast<const uchar *>(data.constData() + pos));
                float f;
                std::memcpy(&f, &raw, sizeof(f));
                args << double(f);
                pos += 4;
            }
            else if (t == 'i')
            {
                if (pos + 4 > data.size())
                    return;
                args << double(qFromBigEndian<qint32>(reinterpret_cast<const uchar *>(data.constData() + pos)));
                pos += 4;
            }
            else if (t == 'd')
            {
                if (pos + 8 > data.size())
                    return;
                quint64 raw = qFromBigEndian<quint64>(reinterpret_cast<const uchar *>(data.constData() + pos));
                double d;
                std::memcpy(&d, &raw, sizeof(d));
                args << d;
                pos += 8;
            }
            else if (t == 'T')
                args << 1.0;
            else if (t == 'F')
                args << 0.0;
            else
                return; // strings and the rest are not used by any command
        }
    }

    handleMessage(QString::fromLatin1(address), args, from, fromPort);
}

SceneEditor *RemoteControl::sceneEditor() const
{
    foreach (QWidget *w, QApplication::allWidgets())
    {
        SceneEditor *se = qobject_cast<SceneEditor *>(w);
        if (se != NULL && se->isVisible())
            return se;
    }
    return NULL;
}

void RemoteControl::reply(const QHostAddress &to, quint16 port, const QByteArray &address,
                          const QList<qint32> &values)
{
    if (m_socket == NULL || to.isNull() || port == 0)
        return;

    QByteArray msg;
    appendOscString(msg, address);
    QByteArray tags(",");
    for (int i = 0; i < values.count(); i++)
        tags.append('i');
    appendOscString(msg, tags);
    foreach (qint32 v, values)
    {
        uchar b[4];
        qToBigEndian<qint32>(v, b);
        msg.append(reinterpret_cast<const char *>(b), 4);
    }
    m_socket->writeDatagram(msg, to, port);
}

void RemoteControl::replyString(const QHostAddress &to, quint16 port, const QByteArray &address,
                                const QByteArray &text)
{
    if (m_socket == NULL || to.isNull() || port == 0)
        return;
    QByteArray msg;
    appendOscString(msg, address);
    appendOscString(msg, ",s");
    appendOscString(msg, text.left(100));
    m_socket->writeDatagram(msg, to, port);
}

void RemoteControl::handleMessage(const QString &address, const QList<double> &args,
                                  const QHostAddress &from, quint16 fromPort)
{
    if (address.startsWith(QString(REMOTE_PREFIX)) == false)
        return;
    const QString cmd = address.mid(int(strlen(REMOTE_PREFIX)));

    ShowManager *sm = ShowManager::instance();

    // ---- liveness / state -------------------------------------------------
    if (cmd == "ping")
    {
        reply(from, fromPort, "/qlc/pong", QList<qint32>() << 1);
        return;
    }
    if (cmd == "status")
    {
        SceneEditor *se = sceneEditor();
        QList<qint32> v;
        v << (se != NULL ? 1 : 0)
          << ((se != NULL && se->remoteIsLinked()) ? 1 : 0)
          << (sm != NULL ? sm->remoteSelectedCount() : 0)
          << ((sm != NULL && sm->remoteIsPlaying()) ? 1 : 0)
          << (se != NULL ? se->remoteFixtureIndex() : 0)
          << (se != NULL ? se->remoteFixtureCount() : 0);
        reply(from, fromPort, "/qlc/status", v);
        replyString(from, fromPort, "/qlc/target",
                    se != NULL ? se->remoteFixtureName().toUtf8() : QByteArray());
        return;
    }

    // Everything below can open a modal dialog (confirmation, warning). It is
    // run from the event loop, never from inside the socket's readyRead
    // handler, otherwise Qt would not deliver any other datagram meanwhile.
    QTimer::singleShot(0, this, [this, cmd, args]() { runCommand(cmd, args); });
}

void RemoteControl::runCommand(const QString &cmd, const QList<double> &args)
{
    ShowManager *sm = ShowManager::instance();

    // ---- Show Manager -------------------------------------------------------
    if (cmd.startsWith("show/") || cmd.startsWith("edit/") || cmd.startsWith("clip/"))
    {
        if (sm == NULL)
            return;
        double arg = args.isEmpty() ? 0.0 : args.first();
        sm->remoteEdit(cmd, arg);
        return;
    }

    // ---- Scene editor ---------------------------------------------------------
    if (cmd == "scene/channel" || cmd == "scene/all/channel")
    {
        if (args.count() < 2)
            return;
        SceneEditor *se = sceneEditor();
        if (se == NULL)
            return;
        int channel = int(args.at(0));   // 1-based, as in the fixture channel list
        int value = int(args.at(1) + 0.5);
        if (channel < 1 || channel > 512)
            return;
        if (value < 0) value = 0;
        if (value > 255) value = 255;
        se->remoteSetChannel(quint32(channel - 1), uchar(value), cmd == "scene/all/channel");
        return;
    }
    if (cmd == "scene/fixture/next" || cmd == "scene/fixture/prev" || cmd == "scene/fixture")
    {
        SceneEditor *se = sceneEditor();
        if (se == NULL)
            return;
        if (cmd == "scene/fixture")
        {
            if (args.isEmpty() == false && args.first() >= 1 && args.first() <= 512)
                se->remoteSelectFixture(int(args.first()), 0);
        }
        else
            se->remoteSelectFixture(0, cmd == "scene/fixture/next" ? 1 : -1);
        return;
    }
    if (cmd == "scene/link")
    {
        SceneEditor *se = sceneEditor();
        if (se == NULL)
            return;
        bool on = args.isEmpty() ? !se->remoteIsLinked() : (args.first() >= 0.5);
        se->remoteLinkAll(on);
        return;
    }
}
