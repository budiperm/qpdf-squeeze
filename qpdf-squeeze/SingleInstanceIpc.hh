// SPDX-License-Identifier: Apache-2.0
// Copyright (c) 2026 QPDF Squeeze Contributors
// Based on qpdf (https://github.com/qpdf/qpdf)

#ifndef QPDF_SQUEEZE_SINGLE_INSTANCE_IPC_HH
#define QPDF_SQUEEZE_SINGLE_INSTANCE_IPC_HH

#include "LaunchRequest.hh"

#include <QObject>
#include <QString>

class QLocalServer;

namespace qpdf_squeeze
{

// Handles single-instance IPC so that multi-file right-clicks from Windows Explorer
// (which spawns one process per selected file) coalesce cleanly into a single batch window.
class SingleInstanceIpc: public QObject
{
    Q_OBJECT

  public:
    explicit SingleInstanceIpc(QObject* parent = nullptr);
    ~SingleInstanceIpc() override;

    static QString serverName(bool quick_mode = false);

    // Returns true if an existing instance accepted the request (caller should exit).
    static bool tryForwardToExisting(LaunchRequest const& request, bool quick_mode = false);

    // Starts listening for requests from subsequent launches.
    bool startListening(bool quick_mode = false);

    // Stops listening so future launches start a fresh instance.
    void stopListening();

  signals:
    void requestReceived(qpdf_squeeze::LaunchRequest const& request);

  private slots:
    void onNewConnection();

  private:
    QLocalServer* server_ = nullptr;
};

} // namespace qpdf_squeeze

#endif // QPDF_SQUEEZE_SINGLE_INSTANCE_IPC_HH
