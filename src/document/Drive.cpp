#include "Drive.h"

#include <QtGlobal>

namespace mv {

Drive::Drive(int sourceId, int targetId, const QString &setting, qreal loudest, QObject *parent)
    : QObject(parent)
    , m_sourceId(sourceId)
    , m_targetId(targetId)
    , m_setting(setting)
    , m_loudest(loudest)
{
}

qreal Drive::amountFor(qreal volume) const
{
    if (m_loudAt <= m_quietAt)
        return volume >= m_loudAt ? 1.0 : 0.0;
    return qBound(0.0, (volume - m_quietAt) / (m_loudAt - m_quietAt), 1.0);
}

void Drive::setSourceId(int id)
{
    if (m_sourceId == id)
        return;
    m_sourceId = id;
    Q_EMIT sourceChanged();
}

} // namespace mv
