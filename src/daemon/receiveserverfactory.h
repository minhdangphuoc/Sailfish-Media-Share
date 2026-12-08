#pragma once

#include <QObject>

namespace MediaShare {
class Settings;
namespace LocalSend { class ReceiveServer; }

// Creates the LocalSend HTTPS receive server (owned by `parent`), or returns nullptr when this
// build has none, in which case LocalSend is send-only. The only place that needs to know
// the concrete server class.
LocalSend::ReceiveServer *createLocalSendReceiveServer(Settings *settings, QObject *parent);

} // namespace MediaShare
