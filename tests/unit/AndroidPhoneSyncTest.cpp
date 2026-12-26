// The rules for copies going round between the PC and a phone, and the QR code
// shown for pairing. The QR sample was read back by the ZXing library.
#undef NDEBUG
#include "../../DK/Core/QrCode.h"
#include "../../DK/Services/PhoneEchoGuard.h"
#include <cassert>
#include <iostream>
#include <string>

namespace {
using dk::PhoneEchoGuard;
using namespace std::chrono_literals;

PhoneEchoGuard::Hash hash(std::uint8_t value) {
    PhoneEchoGuard::Hash out{};
    out[0] = value;
    return out;
}

void testEchoes() {
    const PhoneEchoGuard::Time start{};
    PhoneEchoGuard guard;
    // PC to phone: the phone reports the change it just got, once or twice.
    assert(guard.shouldSend(hash(1), start));
    guard.sending(hash(1), start);
    guard.stored(hash(1));
    assert(!guard.shouldReceive(hash(1), false, start + 1s) && !guard.shouldReceive(hash(1), false, start + 2s));
    // Phone to PC: writing it to the Windows clipboard must not send it back.
    assert(guard.shouldReceive(hash(2), false, start + 3s));
    assert(!guard.shouldSend(hash(2), start + 4s));
    // The user goes back to an earlier text on the PC and then on the phone.
    assert(guard.shouldSend(hash(1), start + 5s));
    guard.sending(hash(1), start + 5s);
    guard.stored(hash(1));
    assert(guard.shouldReceive(hash(2), false, start + 6s));
    // Copying the same text again on the phone later is a new copy.
    assert(guard.shouldReceive(hash(2), false, start + 500s));
    // After a reconnect the phone tells what it holds; only news counts.
    assert(!guard.shouldReceive(hash(2), true, start + 900s) && guard.shouldReceive(hash(3), true, start + 901s));
    // A text the phone refused was never there.
    guard.sending(hash(4), start + 902s);
    assert(guard.shouldReceive(hash(5), true, start + 903s));
    // The window ends.
    guard.sending(hash(6), start + 1000s);
    assert(guard.shouldReceive(hash(6), false, start + 1000s + PhoneEchoGuard::window));
}

void testQrCode() {
    const auto code = dk::core::QrCode::encode("WIFI:T:ADB;S:daste-test0001;P:abcdefghjkmnpqrstuvw;;");
    assert(code && code->size() == 33);
    std::uint64_t digest = 1469598103934665603ull;
    for (int y = 0; y < code->size(); ++y) for (int x = 0; x < code->size(); ++x) digest = (digest ^ code->dark(x, y)) * 1099511628211ull;
    assert(digest == 14035648149428240392ull);
    assert(!code->dark(-1, 0) && !code->dark(0, code->size()));
    assert(dk::core::QrCode::encode(std::string(213, 'x')) && !dk::core::QrCode::encode(std::string(214, 'x')));
}
} // namespace

int main() {
    testEchoes();
    testQrCode();
    std::cout << "Android phone sync rules passed\n";
}
