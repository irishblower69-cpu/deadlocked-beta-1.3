package com.openrac.server.game.campaign;

import com.openrac.common.net.limits.RateLimit;
import com.openrac.common.system.constants.CampaignConstants;
import com.openrac.server.system.constants.CampaignLimits;

/**
 * What one player may still send on each channel of a campaign, none of which uses another's share.
 * Guarded by the lock of the relay budget it belongs to.
 */

public final class CampaignBudget {
    private final RateLimit input = new RateLimit(CampaignLimits.INPUT_BURST, CampaignLimits.INPUT_PER_SECOND);
    private final RateLimit control = new RateLimit(CampaignLimits.CONTROL_BURST, CampaignLimits.CONTROL_PER_SECOND);
    private final Transfer[] transfers = new Transfer[CampaignConstants.MAX_PLAYERS]; // By the recipient's slot.

    /**
     * Spends one message to everybody or one of control.
     * @param channel Input or control. State goes to one recipient and is counted for each.
     * @return Whether it is within the channel's rate.
     */

    public boolean take(CampaignChannel channel) {
        return switch (channel) {
            case INPUT -> input.take();
            case CONTROL -> control.take();
            case STATE -> false;
        };
    }

    /**
     * Spends one piece of a game's memory.
     * @param slot The recipient's slot.
     * @param recipient Its session id.
     * @param length The bytes of the relayed payload, its header included.
     * @return Whether it is within what this recipient may still get.
     */

    public boolean takeState(int slot, int recipient, int length) {
        // Most sessions never transfer a campaign.
        if (transfers[slot] == null || transfers[slot].recipient() != recipient)
            transfers[slot] = new Transfer(recipient, new RateLimit(CampaignLimits.STATE_BURST, CampaignLimits.STATE_PER_SECOND));

        return transfers[slot].limit().take(length - CampaignConstants.HEADER_BYTES);
    }

    /**
     * @param recipient The session id, since a guest can inherit another guest's slot.
     * @param limit The bytes this sender may still send that guest.
     */

    private record Transfer(int recipient, RateLimit limit) {}
}
