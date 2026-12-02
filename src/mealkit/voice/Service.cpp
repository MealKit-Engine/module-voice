#include "mealkit/voice/Service.h"

#include "mealkit/net/Lockstep.h"

namespace mealkit::voice {

Service::Service() = default;
Service::~Service() = default;

void Service::update(net::LockstepSession& session, audio::Engine* audio, const settings::VoiceSettings& settings, bool talkHeld,
                     const std::string& userFolder) {
    m_clock += 1.0 / 60.0; // only spaces out retries of a microphone that would not open
    if (m_userFolder != userFolder) {
        m_userFolder = userFolder;
        m_blocked.load(userFolder.empty() ? std::string() : userFolder + "/" + kBlockListFile);
    }
    if (m_bound != &session) { // a new session (host, join, leave): connect the channel to it
        m_bound = &session;
        m_channel.setSend([&session](const u8* packet, u32 size) { return session.sendVoice(packet, size); });
        session.setVoiceHandler([this](const u8* packet, u32 size) { m_channel.receive(packet, size, m_clock); });
    }

    const bool wanted = settings.mode != settings::VoiceModeSetting::Off;
    m_channel.setMode(static_cast<TalkMode>(settings.mode));
    m_channel.setMicVolume(settings.micVolume);
    if (m_mode != settings.mode || m_openedDevice != settings.inputDevice) { // the player changed the choice: reopen
        m_device.stop();
        m_mode = settings.mode;
        m_openedDevice = settings.inputDevice;
        m_nextOpenTry = 0.0;
    }
    if (wanted && audio && !m_device.running() && m_clock >= m_nextOpenTry) {
        if (!m_device.start(*audio, m_channel, settings.inputDevice)) m_nextOpenTry = m_clock + 5.0; // no microphone: try again later
    }
    if (!wanted) m_device.stop();
    // Speakers still run with voice off, so everyone else can be heard only if the player chose to talk too: nothing opens without a choice
    if (m_device.running()) m_device.update(talkHeld);

    // People the player blocked, by name (the lobby list in player index order)
    const auto& members = session.lobbyMembers();
    for (const auto& member : members) m_channel.muteSlot(member.player, m_blocked.blocked(member.name));
}

void Service::block(const std::string& name, const std::string& userFolder) {
    m_blocked.block(name);
    if (!userFolder.empty()) m_blocked.save(userFolder + "/" + kBlockListFile);
}

void Service::unblock(const std::string& name, const std::string& userFolder) {
    m_blocked.unblock(name);
    if (!userFolder.empty()) m_blocked.save(userFolder + "/" + kBlockListFile);
}

}  // namespace mealkit::voice
