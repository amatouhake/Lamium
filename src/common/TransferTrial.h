#pragma once
#ifdef LAMIUM_FILE_TRANSFER_TRIAL
#include "common/Packets.h"
#include "common/Transfer.h"

// L-506's trial of sending a file in parts: file_transfer_trial builds only.
namespace lamium::common {
struct FileTrialRequest : MessagePacket<FileTrialRequest, ll::network::PacketSide::Server> {
    static constexpr std::string_view CustomPacketId{"lamium:file_trial_request"};
    using MessagePacket::MessagePacket;
};
struct FileTrialReply : MessagePacket<FileTrialReply, ll::network::PacketSide::Client> {
    static constexpr std::string_view CustomPacketId{"lamium:file_trial_reply"};
    using MessagePacket::MessagePacket;
};
}
#endif
