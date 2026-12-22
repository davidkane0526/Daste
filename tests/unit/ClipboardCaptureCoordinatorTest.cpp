#include "ClipboardCaptureCoordinator.h"
#include "NativeCapturePipeline.h"
#include <atomic>
#include <cassert>
#include <cstdint>
#include <vector>

namespace {
class FakePort final : public dk::IClipboardCapturePort {
public:
    dk::ClipboardCaptureObservation observation{dk::ClipboardCaptureStatus::observed, {5, 9}, 100};
    dk::ClipboardCaptureStatus validation = dk::ClipboardCaptureStatus::observed;
    int observeCalls = 0;
    int validateCalls = 0;

    dk::ClipboardCaptureObservation observe() noexcept override {
        ++observeCalls;
        return observation;
    }

    dk::ClipboardCaptureStatus validate(const dk::ClipboardCaptureToken& token) noexcept override {
        ++validateCalls;
        if (validation != dk::ClipboardCaptureStatus::observed) return validation;
        return token.matches(observation.token) ? dk::ClipboardCaptureStatus::observed
                                                : dk::ClipboardCaptureStatus::stale;
    }
};

class FakeReader final : public dk::IClipboardPayloadReader {
public:
    dk::ClipboardPayloadReadStatus status = dk::ClipboardPayloadReadStatus::ok;
    bool mutateClipboard = false;
    bool cancelDuringRead = false;
    bool returnEmptyPayload = false;
    bool namedText = false;
    bool imageOnly = false;

    dk::ClipboardPayloadReadResult read(
        dk::IClipboardCapturePort& port,
        const dk::ClipboardCaptureToken&,
        const std::atomic_bool* cancellation) noexcept override {
        if (cancellation && cancellation->load(std::memory_order_relaxed))
            return {dk::ClipboardPayloadReadStatus::cancelled, {}};
        if (mutateClipboard) {
            auto& fake = static_cast<FakePort&>(port);
            ++fake.observation.token.generation;
        }
        if (cancelDuringRead)
            return {dk::ClipboardPayloadReadStatus::cancelled, {}};

        dk::ClipboardPayloadReadResult result;
        result.status = status;
        if (status == dk::ClipboardPayloadReadStatus::ok && !returnEmptyPayload && imageOnly)
            result.payload.add(dk::ClipboardFormatId::png, std::vector<std::uint8_t>{0x89, 'P', 'N', 'G', 13, 10, 26, 10});
        else if (status == dk::ClipboardPayloadReadStatus::ok && !returnEmptyPayload)
            result.payload.add(dk::ClipboardFormatId::unicodeText, std::vector<std::uint8_t>{65, 0, 0, 0});
        if (namedText) {
            result.named.push_back({"CF_UNICODETEXT", {65, 0, 0, 0}});
            result.namedSyncEligible = true;
        }
        return result;
    }
};

struct FakeAdmission final : dk::ICaptureAdmission {
    bool excluded = false;
    bool sourcePrivacy = false;
    bool uncertain = false;
    bool syncAllowed(const dk::ClipboardCaptureToken&) override { return !excluded; }
    dk::sync::CaptureSource source(const dk::ClipboardCaptureToken&) override {
        dk::sync::CaptureSource s{"win32:notepad.exe"};
        s.privacyExcluded = sourcePrivacy;
        s.uncertainOwner = uncertain;
        return s;
    }
};

struct FakeCommitPort final : dk::sync::ICaptureCommitPort {
    int permitsCalls = 0;
    int newLocalCommits = 0;
    std::uint64_t observation() const noexcept override { return 1; }
    bool permits(std::uint64_t, const dk::sync::CaptureSource&, const dk::ClipboardPayload&) noexcept override {
        ++permitsCalls;
        return true;
    }
    bool committed(const dk::sync::LocalCaptureCommit& record, const dk::ClipboardPayload&) noexcept override {
        if (record.kind == dk::sync::LocalCommitKind::newLocal) ++newLocalCommits;
        return true;
    }
};

// A copied image reaches the iPhone sink only from an ordinary source: never
// from a privacy-marked or uncertain owner, and never by a manual save.
void testMobileImageCapture() {
    FakeAdmission admission;
    struct Store final : dk::ILocalClipboardStore {
        dk::LocalSaveResult saveLocal(const dk::LocalClipboardRecord&) override { return {dk::LocalSaveStatus::inserted, 1, 0}; }
    } store;
    struct Sink final : dk::ILocalTextSyncSink {
        int images = 0;
        void publish(const dk::sync::CaptureSource&, const dk::ClipboardPayload& payload) noexcept override {
            if (payload.contains(dk::ClipboardFormatId::png)) ++images;
        }
    } sink;
    FakePort port;
    FakeReader reader;
    reader.imageOnly = true;
    std::atomic_bool includePrivacy{true};
    dk::sync::CapturePolicy policy;
    policy.allowed = {"win32:notepad.exe"};
    policy.images = true;
    dk::NativeCapturePipeline pipeline(port, reader, admission, store, policy, nullptr, {}, &sink, &includePrivacy);
    auto capture = [&](bool manual = false) {
        ++port.observation.token.generation;
        return pipeline.capture([](std::int64_t) {}, nullptr, manual);
    };
    assert(capture().status == dk::LocalSaveStatus::inserted && sink.images == 1);
    assert(capture(true).status == dk::LocalSaveStatus::inserted && sink.images == 1);
    admission.excluded = true;
    assert(capture().status == dk::LocalSaveStatus::inserted && sink.images == 1);
    admission.excluded = false;
    admission.uncertain = true;
    capture();
    assert(sink.images == 1);
}

void testMobileCapture() {
    FakeAdmission admission;
    struct Store final : dk::ILocalClipboardStore {
        bool partial = false;
        bool lastLocalOnly = false;
        std::string storedSource;
        int prepareCalls = 0;
        int saveCalls = 0;
        dk::LocalSaveStatus status = dk::LocalSaveStatus::inserted;
        bool prepareLocal(dk::LocalClipboardRecord& record) override {
            ++prepareCalls;
            record.partial = partial;
            return true;
        }
        dk::LocalSaveResult saveLocal(const dk::LocalClipboardRecord& record) override {
            ++saveCalls;
            lastLocalOnly = record.localOnly;
            storedSource = record.source;
            if (record.uncertainSource) {
                assert(record.localOnly && !record.namedSyncEligible);
                assert(record.sourceIcon.empty() && record.sourceName == "来源未知");
            }
            return {status, 1, 0};
        }
    } store;
    struct Sink final : dk::ILocalTextSyncSink {
        int published = 0;
        void publish(const dk::sync::CaptureSource& source,const dk::ClipboardPayload& payload) noexcept override {
            assert(source.id == "win32:notepad.exe" && payload.contains(dk::ClipboardFormatId::unicodeText));
            ++published;
        }
    } sink;
    FakePort port;
    FakeReader reader;
    FakeCommitPort syncCommit;
    std::atomic_bool includePrivacy{true};
    dk::sync::CapturePolicy policy;
    policy.allowed = {"win32:notepad.exe"};
    policy.images = true;
    dk::NativeCapturePipeline pipeline(port, reader, admission, store, policy, &syncCommit, "profile-a", &sink, &includePrivacy);
    auto capture = [&](bool manual = false) {
        ++port.observation.token.generation;
        return pipeline.capture([](std::int64_t) {}, nullptr, manual);
    };

    assert(capture().status == dk::LocalSaveStatus::inserted && sink.published == 1 && syncCommit.permitsCalls == 1 && syncCommit.newLocalCommits == 1);
    // The default Windows reader may provide an eligible named representation.
    reader.namedText = true;
    store.status = dk::LocalSaveStatus::duplicate;
    assert(capture().status == dk::LocalSaveStatus::duplicate && sink.published == 2 && syncCommit.permitsCalls == 2 && syncCommit.newLocalCommits == 1);
    assert(capture(true).status == dk::LocalSaveStatus::duplicate && sink.published == 2);

    // P2-2: Password-manager privacy marker (syncAllowed()==false) allows iPhone plain-text projection
    // when includePrivacy=true, while staying excluded from cloud/multi-PC sync (localOnly = true, permits/commits unchanged).
    store.status = dk::LocalSaveStatus::inserted;
    admission.excluded = true;
    assert(capture().status == dk::LocalSaveStatus::inserted && sink.published == 3 && store.lastLocalOnly && syncCommit.permitsCalls == 2 && syncCommit.newLocalCommits == 1);
    store.status = dk::LocalSaveStatus::duplicate;

    // P2-2: Disabling includePrivacy blocks privacy-marked captures from iPhone sync too.
    includePrivacy.store(false);
    assert(capture().status == dk::LocalSaveStatus::duplicate && sink.published == 3);
    admission.excluded = false;

    // P2-2: Password-manager / localClipboardPrivacyExcluded (source.privacyExcluded=true)
    // NEVER writes to local history store or multi-PC syncCommit (returns rejected),
    // yet forwards plain text to iPhone sink iff includePrivacy == true.
    {
        const int prevPrep = store.prepareCalls;
        const int prevSave = store.saveCalls;
        admission.sourcePrivacy = true;
        includePrivacy.store(true);
        assert(capture().status == dk::LocalSaveStatus::rejected && sink.published == 4 &&
               store.prepareCalls == prevPrep && store.saveCalls == prevSave &&
               syncCommit.permitsCalls == 2 && syncCommit.newLocalCommits == 1);
        includePrivacy.store(false);
        assert(capture().status == dk::LocalSaveStatus::rejected && sink.published == 4 &&
               store.prepareCalls == prevPrep && store.saveCalls == prevSave);
        admission.sourcePrivacy = false;
        includePrivacy.store(true);
    }

    // Uncertain owner stays blocked regardless of includePrivacy (both at admission and pipeline gate).
    admission.uncertain = true;
    includePrivacy.store(true);
    assert(capture().status == dk::LocalSaveStatus::rejected && sink.published == 4);
    includePrivacy.store(false);
    assert(capture().status == dk::LocalSaveStatus::rejected && sink.published == 4);
    admission.uncertain = false;
    includePrivacy.store(true);

    // Also verify uncertainOwner stays blocked inside a pipeline with allLocalApplications = true.
    {
        dk::sync::CapturePolicy localAllPolicy = policy;
        localAllPolicy.allLocalApplications = true;
        dk::NativeCapturePipeline localAllPipeline(port, reader, admission, store, localAllPolicy, &syncCommit, "profile-a", &sink, &includePrivacy);
        assert(store.storedSource == "win32:notepad.exe");
        admission.uncertain = true;
        ++port.observation.token.generation;
        assert(localAllPipeline.capture([](std::int64_t) {}, nullptr, false).status == dk::LocalSaveStatus::duplicate && sink.published == 4);
        includePrivacy.store(false);
        ++port.observation.token.generation;
        assert(localAllPipeline.capture([](std::int64_t) {}, nullptr, false).status == dk::LocalSaveStatus::duplicate && sink.published == 4);
        assert(store.storedSource == "local:unknown");
        admission.uncertain = false;
        includePrivacy.store(true);
    }

    // An incomplete read of other formats (e.g. app-private formats Windows 11 Notepad
    // adds) keeps the record local-only, but the plain-text projection still reaches
    // text sinks: they never receive anything except that text.
    store.partial = true;
    assert(capture().status == dk::LocalSaveStatus::duplicate && sink.published == 5);
    // Privacy markers obey includePrivacy even over partial captures.
    includePrivacy.store(false);
    admission.excluded = true;
    assert(capture().status == dk::LocalSaveStatus::duplicate && sink.published == 5);
    admission.excluded = false;
    includePrivacy.store(true);
    store.partial = false;
    store.status = dk::LocalSaveStatus::failed;
    assert(capture().status == dk::LocalSaveStatus::failed && sink.published == 5);
}
}

int main() {
    using namespace dk;
    FakePort port;
    FakeReader reader;

    auto success = ClipboardCaptureCoordinator::capture(port, reader);
    assert(success.captured());
    assert(success.payload.contains(ClipboardFormatId::unicodeText));
    assert(port.observeCalls == 1 && port.validateCalls == 2);

    const int beforeReuse = port.observeCalls;
    auto reused = ClipboardCaptureCoordinator::captureObserved(port, reader, port.observation.token);
    assert(reused.captured() && port.observeCalls == beforeReuse);

    reader.mutateClipboard = true;
    auto stale = ClipboardCaptureCoordinator::capture(port, reader);
    assert(stale.outcome == ClipboardCaptureOutcome::stale && stale.payload.empty());
    reader.mutateClipboard = false;

    reader.status = ClipboardPayloadReadStatus::tooLarge;
    auto oversized = ClipboardCaptureCoordinator::capture(port, reader);
    assert(oversized.outcome == ClipboardCaptureOutcome::tooLarge && oversized.payload.empty());

    reader.status = ClipboardPayloadReadStatus::noFormats;
    auto noFormats = ClipboardCaptureCoordinator::capture(port, reader);
    assert(noFormats.outcome == ClipboardCaptureOutcome::unsupported);

    reader.status = ClipboardPayloadReadStatus::permissionDenied;
    auto denied = ClipboardCaptureCoordinator::capture(port, reader);
    assert(denied.outcome == ClipboardCaptureOutcome::permissionDenied);

    reader.status = ClipboardPayloadReadStatus::ok;
    reader.cancelDuringRead = true;
    std::atomic_bool cancellation{false};
    auto cancelled = ClipboardCaptureCoordinator::capture(port, reader, &cancellation);
    assert(cancelled.outcome == ClipboardCaptureOutcome::cancelled && cancelled.payload.empty());
    reader.cancelDuringRead = false;

    cancellation.store(true);
    const int beforeObserve = port.observeCalls;
    auto cancelledBeforeStart = ClipboardCaptureCoordinator::capture(port, reader, &cancellation);
    assert(cancelledBeforeStart.outcome == ClipboardCaptureOutcome::cancelled);
    assert(port.observeCalls == beforeObserve);
    cancellation.store(false);

    reader.returnEmptyPayload = true;
    auto emptyRead = ClipboardCaptureCoordinator::capture(port, reader);
    assert(emptyRead.outcome == ClipboardCaptureOutcome::failed && emptyRead.payload.empty());
    reader.returnEmptyPayload = false;

    port.observation = {ClipboardCaptureStatus::permissionDenied, {}, 0};
    auto deniedAtObserve = ClipboardCaptureCoordinator::capture(port, reader);
    assert(deniedAtObserve.outcome == ClipboardCaptureOutcome::permissionDenied);

    port.observation = {ClipboardCaptureStatus::observed, {}, 0};
    auto invalidToken = ClipboardCaptureCoordinator::capture(port, reader);
    assert(invalidToken.outcome == ClipboardCaptureOutcome::invalidRequest);

    port.observation = {ClipboardCaptureStatus::observed, {7, 1}, 200};
    port.validation = ClipboardCaptureStatus::unavailable;
    auto unavailableAfterRead = ClipboardCaptureCoordinator::capture(port, reader);
    assert(unavailableAfterRead.outcome == ClipboardCaptureOutcome::unavailable);
    testMobileCapture();
    testMobileImageCapture();
}
