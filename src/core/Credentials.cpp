#include "Credentials.h"

#include <QEventLoop>
#include <qt6keychain/keychain.h>

namespace {
const QString kService = QStringLiteral("app.phosphor.connection");
}

Credentials::Credentials(QObject *parent)
    : QObject(parent)
{
}

void Credentials::setPassword(const QString &connectionId, const QString &password)
{
    if (password.isEmpty()) {
        removePassword(connectionId);
        return;
    }
    auto *job = new QKeychain::WritePasswordJob(kService);
    job->setAutoDelete(true);
    job->setKey(connectionId);
    job->setTextData(password);
    QEventLoop loop;
    connect(job, &QKeychain::Job::finished, &loop, &QEventLoop::quit);
    job->start();
    loop.exec();
}

void Credentials::removePassword(const QString &connectionId)
{
    auto *job = new QKeychain::DeletePasswordJob(kService);
    job->setAutoDelete(true);
    job->setKey(connectionId);
    job->start();
}

QString Credentials::password(const QString &connectionId) const
{
    QKeychain::ReadPasswordJob job(kService);
    job.setAutoDelete(false);
    job.setKey(connectionId);
    QEventLoop loop;
    connect(&job, &QKeychain::Job::finished, &loop, &QEventLoop::quit);
    job.start();
    loop.exec();
    return job.error() == QKeychain::NoError ? job.textData() : QString();
}

bool Credentials::hasPassword(const QString &connectionId) const
{
    return !password(connectionId).isEmpty();
}
