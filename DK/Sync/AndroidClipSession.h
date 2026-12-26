#pragma once
#include "AdbConnection.h"

namespace dk::sync::adb {
// What one PC and one phone share after pairing. The secret proves both ways:
// the phone's own certificate changes on every start and proves nothing.
struct PhoneIdentity {
    std::string folder;                     // 8 hex digits, this PC's folder on the phone
    std::array<std::uint8_t, 32> secret{};
    static std::optional<PhoneIdentity> create();
};

enum class SessionFailure {
    none,
    connectionLost,
    forgotten,       // the phone no longer has our secret: pair again
    wrongPhone,      // it answered without knowing the secret
    helperFailed     // the helper could not start on this phone
};

struct ClipEvent {
    enum class Kind { text, stored, note, status, pong };
    Kind kind = Kind::note;
    std::string text;            // text: UTF-8; note: the reason, never clipboard content
    bool sensitive = false;
    bool catchUp = false;        // read after a reconnect, may already be known here
    std::uint32_t sequence = 0;  // stored: which sendText
    std::uint8_t result = 0;     // stored: 0 ok, 1 refused, 2 not stored, 3 invalid
};

// The clipboard helper on the phone (android-helper/) over one ADB connection:
// starts it when needed, checks both identities, then carries text both ways.
class AndroidClipSession {
public:
    static constexpr std::size_t maxText = 64 * 1024;

    // Right after pairing, while the user is watching: gives the phone the secret.
    static bool enroll(AdbConnection& adb, const PhoneIdentity& identity);
    // Stops the helper and deletes everything Daste put on the phone.
    static bool remove(AdbConnection& adb, const PhoneIdentity& identity);

    // details: for helperFailed, what the phone said, one line each: its model
    // and Android version and the helper's own start-up log. Never clipboard text.
    static std::unique_ptr<AndroidClipSession> open(AdbConnection& adb, const PhoneIdentity& identity,
                                                    std::span<const std::uint8_t> helper, SessionFailure* failure = nullptr,
                                                    std::vector<std::string>* details = nullptr);

    const std::map<std::string, std::string>& info() const noexcept { return info_; }
    // From any thread. The answer arrives as a `stored` event.
    bool sendText(std::uint32_t sequence, std::string_view utf8, bool sensitive);
    // The phone ends a connection that is silent for 45 seconds.
    bool ping();
    // From one thread. An empty result is a lost connection.
    std::optional<ClipEvent> next(int timeoutMs);
    void close() noexcept { stream_->close(); }

private:
    explicit AndroidClipSession(std::unique_ptr<apple::IByteStream> stream) : stream_(std::move(stream)) {}
    bool send(std::uint8_t type, std::span<const std::uint8_t> body);
    std::optional<std::pair<std::uint8_t, Bytes>> receive(int timeoutMs);
    bool authenticate(const PhoneIdentity& identity, bool& answered);

    std::unique_ptr<apple::IByteStream> stream_;
    std::unique_ptr<apple::IByteStream> keeper_; // the shell that a helper started in the foreground lives in
    std::map<std::string, std::string> info_;
};
} // namespace dk::sync::adb
