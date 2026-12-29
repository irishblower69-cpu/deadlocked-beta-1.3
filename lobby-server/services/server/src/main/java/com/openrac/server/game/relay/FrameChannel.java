package com.openrac.server.game.relay;

import com.openrac.common.model.games.OnlineGame;
import com.openrac.common.net.packets.model.relay.RoomChannel;
import com.openrac.server.game.campaign.CampaignChannel;
import com.openrac.server.game.rac4.ArenaChannels;

import java.util.Set;

/**
 * What a relayed frame's channel means in the game that sent it. The games number some of theirs
 * differently.
 * @param shared The channel, null for everything but those both games have.
 * @param campaign The campaign's channel, or null.
 * @param name What its game calls it, or null.
 * @param momentary Whether its frames are of no use after a while.
 */

record FrameChannel(RoomChannel shared, CampaignChannel campaign, String name, boolean momentary) {
    /* What is of no use later: movement and what goes with a moment of it. The next one replaces
       it, or a late one would only surprise the player. The game picks the same frames. A request
       to replay the objects is no such moment, as the game makes some of them only once. */
    private static final Set<RoomChannel> momentaryChannels = Set.of(RoomChannel.PLAYER_STATE_CHANGE, RoomChannel.VEHICLE_UPDATE,
            RoomChannel.PLAYER_STATE_STREAM, RoomChannel.HIT_CLAIM, RoomChannel.WEAPON_FIRE, RoomChannel.KNOCKBACK, RoomChannel.TALKING_FLAG);

    /**
     * @param game The sender's game.
     * @param id The channel byte of a room packet, or -1 for any other frame.
     * @param payload The whole payload, kind byte first.
     * @return What the channel means there.
     */

    static FrameChannel read(OnlineGame game, int id, byte[] payload) {
        return switch (game) {
            case UP_YOUR_ARSENAL -> readArsenal(id);
            case DEADLOCKED -> readArena(id, payload);
        };
    }

    /**
     * @param id The channel byte, or -1.
     * @return Up Your Arsenal's channel.
     */

    private static FrameChannel readArsenal(int id) {
        RoomChannel channel = RoomChannel.get(id);

        // Other frames have no channel.
        if (channel == null) return new FrameChannel(null, null, null, false);

        return new FrameChannel(channel, null, channel.name(), momentaryChannels.contains(channel));
    }

    /**
     * @param id The channel byte, or -1.
     * @param payload The whole payload.
     * @return Deadlocked's channel, in a match or in the campaign.
     */

    private static FrameChannel readArena(int id, byte[] payload) {
        CampaignChannel campaign = CampaignChannel.find(payload);

        // What the games of a campaign agree on has to arrive.
        if (campaign != null) return new FrameChannel(null, campaign, campaign.name(), campaign != CampaignChannel.CONTROL);

        // What comes after a match's channels is numbered differently.
        RoomChannel channel = ArenaChannels.isShared(id) ? RoomChannel.get(id) : null;
        boolean momentary = ArenaChannels.isTalking(id) || channel != null && momentaryChannels.contains(channel);

        return new FrameChannel(channel, null, ArenaChannels.getName(id), momentary);
    }
}
