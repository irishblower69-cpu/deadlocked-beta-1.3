package com.openrac.server.game.room;

import com.openrac.server.game.party.Party;
import com.openrac.server.game.session.Session;
import com.openrac.server.net.datagrams.SecureLink;
import com.openrac.server.system.constants.MessageConstants;

/**
 * Whom a room packet may name and reach, for the rules of each game's channels.
 * @param party The party the packets are relayed in.
 * @param seats Who holds each slot.
 */

public record SenderRules(Party party, SeatTable seats) {

    /**
     * @param send The send.
     * @param slot The slot it names.
     * @return Whether its sender holds that slot.
     */

    public boolean isHolder(RelaySend send, int slot) {
        return seats.getHolder(slot) == send.sender();
    }

    /**
     * @param send A movement packet.
     * @return Whether its sender has the local player it is for.
     */

    public boolean isOwnStream(RelaySend send) {
        return seats.hasSeat(send.sender(), send.message().getByte(MessageConstants.STREAM_FLAGS_OFFSET) >> 1 & 1);
    }

    /**
     * @param send A hit claim, which the shooter's owner tells the target's.
     * @return Whether it goes from the one to the other.
     */

    public boolean isClaimant(RelaySend send) {
        return isHolder(send, send.message().getByte(MessageConstants.HIT_CLAIM_SHOOTER_OFFSET))
                && isForHolder(send, send.message().getByte(MessageConstants.HIT_CLAIM_TARGET_OFFSET));
    }

    /**
     * @param send The send.
     * @param slot The slot it names.
     * @return Whether it goes to the holder of that slot alone, whose game repeats movement and so
     * knows claims.
     */

    private boolean isForHolder(RelaySend send, int slot) {
        Session holder = seats.getHolder(slot);
        SecureLink link = holder == null ? null : holder.getDatagrams().getSecure();

        return holder != null && send.target() == holder.getId() && link != null && link.hasRepeats();
    }

    /**
     * @param send The send.
     * @return Whether it goes to the party's host alone.
     */

    public boolean isToHost(RelaySend send) {
        return send.target() == party.getHost().getId();
    }
}
