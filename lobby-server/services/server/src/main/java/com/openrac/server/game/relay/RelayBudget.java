package com.openrac.server.game.relay;

import com.openrac.common.net.limits.RateLimit;
import com.openrac.common.system.constants.CampaignConstants;
import com.openrac.server.game.campaign.CampaignBudget;
import com.openrac.server.game.campaign.CampaignChannel;
import com.openrac.server.game.party.Party;
import com.openrac.server.system.constants.RelayConstants;
import com.openrac.server.system.constants.RepeatConstants;

/**
 * How much one session may relay. The TCP and the authenticated UDP loop spend the same budgets,
 * which this object's own lock guards.
 */

public final class RelayBudget {
    private final RateLimit movement = new RateLimit(RelayConstants.RELAY_BURST, RelayConstants.RELAY_PER_SECOND);
    private final RateLimit copies = new RateLimit(RepeatConstants.COPY_BURST, RepeatConstants.COPIES_PER_SECOND);
    private final RateLimit frames = new RateLimit(RelayConstants.RELAY_FLOOD_BURST, RelayConstants.RELAY_FLOOD_PER_SECOND);
    private final RateLimit bytes = new RateLimit(RelayConstants.RELAY_BYTES_BURST, RelayConstants.RELAY_BYTES_PER_SECOND);

    private final CampaignBudget campaign = new CampaignBudget();

    /**
     * Spends one frame of the aggregate budgets and of the one for its kind.
     * @param frame One relay, before the party checks its contents.
     * @param stamped Whether it came with the movement, where only copies of events are not movement.
     * @param target The recipient's session id or the broadcast target.
     * @return The reason to refuse it, or null when within budget.
     */

    public synchronized DropReason take(RelayFrame frame, boolean stamped, int target) {
        // Every relay counts against the shared frame limit.
        if (!frames.take()) return DropReason.FLOOD;

        CampaignChannel channel = frame.getCampaign();

        // The game paces a separate memory transfer to each recipient.
        if (channel == CampaignChannel.STATE && !frame.isOversized() && !stamped) return takeState(frame, target);

        // Every other relay costs its full length.
        if (!bytes.take(frame.getLength())) return DropReason.FLOOD;

        // Malformed frames still cost bandwidth.
        if (frame.isOversized()) return DropReason.SIZE;

        // State cannot travel as stamped movement.
        if (channel == CampaignChannel.STATE) return DropReason.INVALID;

        // The other two have rates of their own.
        if (channel != null) return campaign.take(channel) ? null : DropReason.RATE;

        // A copy costs far more than the event on TCP.
        if (stamped && !frame.isMovement()) return copies.take() ? null : DropReason.RATE;

        // Only replaceable movement has its own tighter rate.
        if (frame.isReplaceable() && !movement.take()) return DropReason.RATE;

        return null;
    }

    /**
     * @param frame A campaign state piece.
     * @param target The intended recipient.
     * @return The limit reached, or null.
     */

    private DropReason takeState(RelayFrame frame, int target) {
        Party party = frame.getSender().getParty();
        int length = frame.getLength();

        // Only actual campaign recipients get a transfer budget.
        int slot = party == null || !party.getSettings().isCampaign() ? -1 : party.getRelay().getRecipientSlot(frame.getSender(), target);

        // Never allocate a budget for an arbitrary session id.
        if (slot < 0 || slot >= CampaignConstants.MAX_PLAYERS) return bytes.take(length) ? null : DropReason.FLOOD;

        boolean allowed = campaign.takeState(slot, target, length);

        // Excess pieces still pay full price against the sender's flood limit.
        if (allowed) length = Math.ceilDiv(length, Math.max(1, party.getMembers().size() - 1));

        // Floods earn strikes even after the channel runs dry.
        if (!bytes.take(length)) return DropReason.FLOOD;

        return allowed ? null : DropReason.RATE;
    }
}
