package com.openrac.server.game.room;

import com.openrac.common.net.packets.model.relay.RelayKind;
import com.openrac.common.net.packets.model.relay.RoomChannel;
import com.openrac.common.system.constants.ResultConstants;
import com.openrac.server.game.session.Session;
import com.openrac.server.system.constants.MessageConstants;

/**
 * One send as the relay judges it: the raw bytes, who sent it to whom, and what the sender is.
 * @param sender The member who sent it.
 * @param client The sender's client index, -1 without a slot.
 * @param host Whether the sender hosts the party.
 * @param target The session id it is addressed to, or zero for everyone.
 * @param data The raw bytes.
 * @param message The decoded send, or null when it is malformed.
 */

public record RelaySend(Session sender, int client, boolean host, int target, byte[] data, GameMessage message) {
    /**
     * @return Whether it goes to every member.
     */

    public boolean isBroadcast() {
        return target == 0;
    }

    /**
     * Tells whether an accepted room packet certifies the match's end. A unicast or an unreliable
     * typed frame cannot, since not every player hears it. The games share the packet's head.
     * @param lastReason The highest number a match of the game ends with.
     * @param flags The game's reliable send bits.
     * @return Whether it is the host's end broadcast with a known reason.
     */

    public boolean isMatchEnd(int lastReason, int flags) {
        // Only the host's broadcast ends a match.
        if (!host || !isBroadcast() || message.getByte(1) != RoomChannel.MATCH_STATE.ordinal()) return false;

        int reason = message.getByte(MessageConstants.MATCH_REASON_OFFSET);

        return message.getByte(MessageConstants.MATCH_EVENT_OFFSET) == MessageConstants.MATCH_END_EVENT
                && reason > ResultConstants.UNFINISHED && reason <= lastReason && isReliable(flags);
    }

    /**
     * @param flags The game's reliable send bits.
     * @return Whether this packet requests reliable delivery.
     */

    public boolean isReliable(int flags) {
        return data[0] == RelayKind.ROOM_PACKET.ordinal() || (data[1] & flags) != 0;
    }
}
