#include "SleepInhibitor.h"

#include <dbus/dbus.h>
#include <unistd.h>

namespace vpo {
namespace {
constexpr const char *application = "VibeOrgan VPO";
constexpr const char *reason = "VibeOrgan VPO is playing";

// A private connection, so that closing it never disturbs a toolkit's shared connection.
DBusConnection *connect(DBusBusType type) {
    DBusError error;
    dbus_error_init(&error);
    DBusConnection *connection = dbus_bus_get_private(type, &error);
    dbus_error_free(&error);
    if (connection)
        dbus_connection_set_exit_on_disconnect(connection, false);
    return connection;
}

void disconnect(DBusConnection *connection) {
    dbus_connection_close(connection);
    dbus_connection_unref(connection);
}

DBusMessage *call(DBusConnection *connection, DBusMessage *message) {
    DBusError error;
    dbus_error_init(&error);
    DBusMessage *reply =
        dbus_connection_send_with_reply_and_block(connection, message, 2000, &error);
    dbus_message_unref(message);
    dbus_error_free(&error);
    return reply;
}

int logindLock() {
    DBusConnection *connection = connect(DBUS_BUS_SYSTEM);
    if (!connection)
        return -1;
    int fd = -1;
    if (DBusMessage *message = dbus_message_new_method_call(
            "org.freedesktop.login1", "/org/freedesktop/login1",
            "org.freedesktop.login1.Manager", "Inhibit")) {
        const char *what = "sleep:idle";
        const char *mode = "block";
        dbus_message_append_args(message, DBUS_TYPE_STRING, &what, DBUS_TYPE_STRING,
                                 &application, DBUS_TYPE_STRING, &reason, DBUS_TYPE_STRING,
                                 &mode, DBUS_TYPE_INVALID);
        if (DBusMessage *reply = call(connection, message)) {
            DBusError error;
            dbus_error_init(&error);
            if (!dbus_message_get_args(reply, &error, DBUS_TYPE_UNIX_FD, &fd,
                                       DBUS_TYPE_INVALID))
                fd = -1;
            dbus_error_free(&error);
            dbus_message_unref(reply);
        }
    }
    disconnect(connection);
    return fd;
}

// Returns the cookie, or 0. The ScreenSaver service drops an inhibition when its client
// disconnects, so the connection that took it stays open until release.
unsigned screenSaverInhibit(DBusConnection *&connection) {
    connection = connect(DBUS_BUS_SESSION);
    if (!connection)
        return 0;
    dbus_uint32_t cookie = 0;
    if (DBusMessage *message = dbus_message_new_method_call(
            "org.freedesktop.ScreenSaver", "/org/freedesktop/ScreenSaver",
            "org.freedesktop.ScreenSaver", "Inhibit")) {
        dbus_message_append_args(message, DBUS_TYPE_STRING, &application, DBUS_TYPE_STRING,
                                 &reason, DBUS_TYPE_INVALID);
        if (DBusMessage *reply = call(connection, message)) {
            DBusError error;
            dbus_error_init(&error);
            if (!dbus_message_get_args(reply, &error, DBUS_TYPE_UINT32, &cookie,
                                       DBUS_TYPE_INVALID))
                cookie = 0;
            dbus_error_free(&error);
            dbus_message_unref(reply);
        }
    }
    if (!cookie) {
        disconnect(connection);
        connection = nullptr;
    }
    return cookie;
}

void screenSaverRelease(DBusConnection *connection, dbus_uint32_t cookie) {
    if (DBusMessage *message = dbus_message_new_method_call(
            "org.freedesktop.ScreenSaver", "/org/freedesktop/ScreenSaver",
            "org.freedesktop.ScreenSaver", "UnInhibit")) {
        dbus_message_append_args(message, DBUS_TYPE_UINT32, &cookie, DBUS_TYPE_INVALID);
        if (DBusMessage *reply = call(connection, message))
            dbus_message_unref(reply);
    }
    disconnect(connection);
}
}

SleepInhibitor::~SleepInhibitor() {
    release();
}

void SleepInhibitor::acquire() noexcept {
    if (active())
        return;
    lock_ = logindLock();
    // The console screen stays readable; failure here still keeps the computer awake.
    DBusConnection *connection = nullptr;
    screenSaver_ = screenSaverInhibit(connection);
    screenConnection_ = connection;
}

void SleepInhibitor::release() noexcept {
    if (lock_ >= 0)
        ::close(lock_);
    lock_ = -1;
    if (screenSaver_)
        screenSaverRelease(static_cast<DBusConnection *>(screenConnection_), screenSaver_);
    screenSaver_ = 0;
    screenConnection_ = nullptr;
}
}
