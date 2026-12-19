/*
  Q Light Controller Plus
  reapersync.cpp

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

#include <QUdpSocket>
#include <QHostAddress>
#include <QtEndian>
#include <QDebug>
#include <cstring>

#include "reapersync.h"

// Hard limit: ignore anything above 24 hours (garbage protection)
#define MAX_MS (24u * 3600u * 1000u)

ReaperSync::ReaperSync(QObject *parent)
    : QObject(parent)
    , m_socket(nullptr)
    , m_playing(false)
    , m_lastMs(0)
{
}

ReaperSync::~ReaperSync()
{
    stop();
}

bool ReaperSync::start(quint16 port)
{
    stop();

    QUdpSocket *sock = new QUdpSocket(this);
    if (sock->bind(QHostAddress::Any, port,
                   QAbstractSocket::ShareAddress | QAbstractSocket::ReuseAddressHint) == false)
    {
        qWarning() << "[ReaperSync] cannot bind UDP port" << port << sock->errorString();
        delete sock;
        return false;
    }

    m_socket = sock;
    connect(m_socket, SIGNAL(readyRead()), this, SLOT(slotReadyRead()));
    qDebug() << "[ReaperSync] listening on UDP port" << port;
    return true;
}

void ReaperSync::stop()
{
    if (m_socket != nullptr)
    {
        m_socket->close();
        delete m_socket;
        m_socket = nullptr;
    }
    m_playing = false;
    m_lastMs = 0;
}

bool ReaperSync::isActive() const
{
    return m_socket != nullptr;
}

quint16 ReaperSync::port() const
{
    return m_socket != nullptr ? m_socket->localPort() : 0;
}

bool ReaperSync::isPlaying() const
{
    return m_playing;
}

void ReaperSync::slotReadyRead()
{
    // Bounded loop: never let a flood of packets starve the GUI thread
    int budget = 256;
    while (m_socket != nullptr && m_socket->hasPendingDatagrams() && budget-- > 0)
    {
        qint64 size = m_socket->pendingDatagramSize();
        if (size <= 0 || size > 65536)
        {
            // discard invalid datagram
            QByteArray dump(65536, 0);
            m_socket->readDatagram(dump.data(), dump.size());
            continue;
        }
        QByteArray data;
        data.resize(int(size));
        qint64 got = m_socket->readDatagram(data.data(), data.size());
        if (got <= 0)
            continue;
        data.resize(int(got));
        handlePacket(data);
    }
}

/** Read a 4-byte padded OSC string starting at 'pos'. Advances 'pos'.
 *  Returns false on malformed data. */
static bool readOscString(const QByteArray &d, int &pos, QByteArray &out)
{
    if (pos < 0 || pos >= d.size())
        return false;
    int end = d.indexOf('\0', pos);
    if (end < 0)
        return false;
    out = d.mid(pos, end - pos);
    int len = end - pos + 1;
    len = (len + 3) & ~3; // pad to a multiple of 4
    if (pos + len > d.size())
        return false;
    pos += len;
    return true;
}

void ReaperSync::handlePacket(const QByteArray &data, int depth)
{
    if (data.size() < 4 || depth > 4)
        return;

    if (data.startsWith("#bundle"))
    {
        // "#bundle\0" + 8 bytes timetag + (int32 size + element)*
        int pos = 16;
        while (pos + 4 <= data.size())
        {
            qint32 sz = qFromBigEndian<qint32>(reinterpret_cast<const uchar *>(data.constData() + pos));
            pos += 4;
            if (sz <= 0 || pos + sz > data.size())
                return;
            handlePacket(data.mid(pos, sz), depth + 1);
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

    // a message without type tag string has no arguments we can use
    if (readOscString(data, pos, tags) == false || tags.startsWith(',') == false)
        return;

    QList<double> args;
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
        else if (t == 's')
        {
            QByteArray dummy;
            if (readOscString(data, pos, dummy) == false)
                return;
            args << 0.0;
        }
        else
            return; // unknown type: stop parsing this message, safely
    }

    handleMessage(QString::fromLatin1(address), tags, args);
}

void ReaperSync::handleMessage(const QString &address, const QByteArray &, const QList<double> &args)
{
    if (args.isEmpty())
        return;

    double v = args.first();

    if (address == QLatin1String("/time"))
    {
        // REAPER sends the playhead position in seconds
        if (v < 0.0)
            v = 0.0;
        double ms = v * 1000.0;
        if (ms > double(MAX_MS))
            return;
        m_lastMs = quint32(ms + 0.5);
        emit position(m_lastMs);
    }
    else if (address == QLatin1String("/play"))
    {
        if (v > 0.5)
        {
            if (m_playing == false)
            {
                m_playing = true;
                emit transportPlay(m_lastMs);
            }
        }
        else if (m_playing)
        {
            m_playing = false;
            emit transportStop();
        }
    }
    else if ((address == QLatin1String("/stop") || address == QLatin1String("/pause")) && v > 0.5)
    {
        if (m_playing)
        {
            m_playing = false;
            emit transportStop();
        }
    }
}
