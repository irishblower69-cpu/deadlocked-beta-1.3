package com.openrac.server.game.party;

import io.netty.channel.Channel;

import com.openrac.common.net.packets.Packets;
import com.openrac.common.net.packets.model.OutgoingPacket;
import com.openrac.common.net.packets.model.party.MatchState;
import com.openrac.common.net.packets.model.relay.RoomChannel;
import com.openrac.common.utils.Clock;
import com.openrac.common.utils.logger.Log;
import com.openrac.server.game.room.GameRelay;
import com.openrac.server.game.relay.CompactBundle;
import com.openrac.server.game.relay.Downlink;
import com.openrac.server.game.relay.Downlink.Parcel;
import com.openrac.server.game.relay.DropReason;
import com.openrac.server.game.relay.RelayFrame;
import com.openrac.server.game.relay.RelayState;
import com.openrac.server.game.relay.StateBundle;
import com.openrac.server.game.session.Session;
import com.openrac.server.net.datagrams.SecureLink;
import com.openrac.server.system.constants.RepeatConstants;

import java.util.ArrayList;
import java.util.Collection;
import java.util.List;
import java.util.Objects;
import java.util.concurrent.TimeUnit;

/**
 * Passes a match's movement on: checked and stamped under the party's own lock, then gathered for
 * each recipient, and encrypted and sent once the lock is free. Methods without a lock of their own
 * are called with it held.
 */

public final class MovementRelay {
    private static final GenerationCounter generations = new GenerationCounter();

    private final Party party;
    private final PartyRelay relay;
    private final GameRelay rules; // Null for a game whose frames the server cannot read.

    private final MovementLedger ledger = new MovementLedger();
    private int generation; // Zero while no match runs.

    private long flushedAt; // When the last datagrams left.
    private int waiting; // Generation that scheduled the pending flush, or zero.

    /**
     * @param party The party whose members move.
     * @param relay The relay that knows who gets what.
     * @param rules The game's rules, or null.
     */

    MovementRelay(Party party, PartyRelay relay, GameRelay rules) {
        this.party = party;
        this.relay = relay;
        this.rules = rules;
    }

    /**
     * Starts a new movement generation, for a new match or a change in membership.
     */

    void refresh() {
        // Only a started match gets a generation.
        generation = party.getState() == MatchState.STARTED ? ledger.next(generations) : 0;
        ledger.begin(generation, party.getMembers().stream().filter(member -> !party.isJoining(member)).toList());

        // An old timer must never drain a later match.
        if (generation == 0) {
            waiting = 0;
            flushedAt = 0;
        }

        OutgoingPacket packet = new OutgoingPacket(Packets.STATE_GENERATION.ordinal());

        packet.writeInt(generation);

        // Only negotiated links understand the generation packet.
        for (Session member : party.getMembers()) if (member.getDatagrams().hasState() && !party.isJoining(member)) member.send(packet);

        Log.debug("Relay state party=" + party.getCode() + " gen=" + Integer.toUnsignedString(generation) + " host=" + party.getHost().getId() + ".");
    }

    /**
     * Forgets a member that leaves.
     * @param session The session leaving.
     */

    void remove(Session session) {
        ledger.remove(session);
    }

    /**
     * Forgets what a member had yet to confirm on a connection it lost.
     * @param session The session that resumed.
     */

    void resume(Session session) {
        ledger.resume(session);
    }

    /**
     * Commits a movement sequence only after the ordinary checks, on either transport.
     * @param sender The member that sent the state.
     * @param target A member's session id, or the broadcast target.
     * @param frame The relayed frame.
     * @param data The complete payload, beginning with the relay kind.
     * @param state The parsed state header.
     * @return Why the frame was dropped, or null when it was delivered or had no recipient.
     */

    public DropReason pass(Session sender, int target, RelayFrame frame, byte[] data, RelayState state) {
        synchronized (party) {
            // Only admitted members of this party's relay may send state.
            if (rules == null || sender.getParty() != party || party.isJoining(sender) || !state.isEligible(frame)) return DropReason.INVALID;

            // A frame from another match or a retired generation is stale.
            if (!ledger.isAccepted(sender, state.generation())) return DropReason.STALE;

            // State frames pass the same checks as ordinary relay.
            if (!rules.accept(sender, target, data, true)) return DropReason.INVALID;

            // A send racing a departure is not an error.
            if (!relay.canReach(sender, target)) {
                // Building the message costs more than the check.
                if (Log.isVerbose()) Log.verbose("Relay state ignored party=" + party.getCode() + " session=" + sender.getId()
                        + " client=" + party.getSlot(sender) + " target=" + target + " seq=" + Integer.toUnsignedString(state.sequence())
                        + " reason=no-recipient.");

                return null;
            }

            // Replayed or reordered movement is dropped.
            if (!ledger.accept(sender, state.generation(), state.sequence(), (int) (frame.getKey() & 1))) return DropReason.STALE;

            note(sender, target, frame, data);

            RelayState.Delivery delivery = state.new Delivery(frame, data, party.getSlot(sender));
            boolean paired = party.isHost(sender) && rules.hasPendingPair();

            relay.deliver(sender, target, member -> hand(member, frame, delivery, paired));

            return null;
        }
    }

    /**
     * Gives a frame to one recipient: into its queue, or at once when it confirms nothing.
     * @param member The recipient.
     * @param frame The frame.
     * @param delivery The same frame with its stamp.
     * @param paired Whether the frame belongs between the halves of a wide publication.
     */

    private void hand(Session member, RelayFrame frame, RelayState.Delivery delivery, boolean paired) {
        Session sender = frame.getSender();

        // One console hands its own players' movement around itself.
        if (member.getClient().isBot() || sender.getClient().getOwner() == member) return;

        // An older game knows only the generation it was told last.
        if (!ledger.isReadable(member, delivery.getGeneration())) return;

        SecureLink link = member.getDatagrams().getSecure();

        // Older games confirm nothing and get each frame alone.
        if (link == null || !link.hasRepeats()) {
            // Others cannot tell copies and parts from the whole.
            if (!delivery.isCopy() && !frame.isPart()) delivery.send(member, relay.isTyped(member), paired);

            return;
        }

        Downlink downlink = ledger.getDownlink(member, link);

        // The whole packet follows and has a part's ticks too.
        if (frame.isPart() && !ledger.isPartDue(downlink, party.getSlot(sender), frame, delivery.getTime())) return;

        downlink.add(delivery);
    }

    /**
     * Takes a sample from a member that repeats them, before anything is checked or counted. The
     * caller holds the party's lock until the sample is relayed, so that no newer one overtakes it.
     * @param sender The member that sent it.
     * @param state The sample's stamp.
     * @param repeated Whether a newer sample came along with it.
     * @return Whether it was not handled before.
     */

    public boolean claim(Session sender, RelayState state, boolean repeated) {
        synchronized (party) {
            // A replaced link cannot advance the new window.
            if (state.link() != sender.getDatagrams().getSecure()) return false;

            return ledger.claim(sender, state.generation(), state.sequence(), repeated);
        }
    }

    /**
     * Takes what a short bundle says about its sender and writes its numbers out.
     * @param sender The member that sent it.
     * @param link The link that received the bundle.
     * @param bundle The bundle.
     * @param now The receive time in nanoseconds.
     * @return The expanded bundle, or null outside the sender's match.
     */

    public StateBundle expand(Session sender, SecureLink link, CompactBundle bundle, long now) {
        synchronized (party) {
            // A delayed bundle must not recreate a departed member's queue.
            if (generation == 0 || sender.getParty() != party || party.getSlot(sender) < 0 || party.isJoining(sender)
                    || link != sender.getDatagrams().getSecure()) return null;

            StateBundle expanded = ledger.expand(sender, bundle, relay::getMember);
            StateBundle.Sample newest = expanded.samples().getLast();

            // The old roster may name different players in these seats.
            if (newest.getGeneration() == generation)
                ledger.getDownlink(sender, link).setWanted(bundle.wanted(), generation, newest.getSequence(), now);

            return expanded;
        }
    }

    /**
     * Stops repeating what a member has handled.
     * @param member The member.
     * @param link The link that received the acknowledgments.
     * @param acks What it handled, by source.
     * @param now The receive time in nanoseconds.
     */

    public void confirm(Session member, SecureLink link, List<StateBundle.Ack> acks, long now) {
        synchronized (party) {
            // A reconnect starts its own queue.
            if (link == member.getDatagrams().getSecure()) ledger.confirm(member, acks, now);
        }
    }

    /**
     * @param bots Members whose movement came in one stream.
     * @return What was handled of each, leaving out those of whom nothing was.
     */

    public List<StateBundle.Ack> getReceipts(Collection<Session> bots) {
        synchronized (party) {
            return ledger.getReceipts(bots);
        }
    }

    /**
     * Keeps the summary of a movement frame for fair play and for the sender's own receipts. A
     * part counts too, as nobody can tell yet whether its whole packet follows.
     * @param sender The member that sent it.
     * @param target Whom it is for.
     * @param frame The frame.
     * @param data Its payload.
     */

    void note(Session sender, int target, RelayFrame frame, byte[] data) {
        party.getConduct().observeMovement(sender, frame);

        // Only movement another player saw can be reported.
        if (generation != 0 && frame.getChannel() == RoomChannel.PLAYER_STATE_STREAM && relay.canReach(sender, target))
            sender.getEvidence().getMovement().add(generation, data, Clock.now());
    }

    /**
     * Sends what came for the recipients. In a larger party it waits a moment after the last time,
     * so that the samples of several players share a datagram. The caller must not hold the party's
     * lock, as encrypting for a full party would hold up everybody's movement.
     * @param now The time in nanoseconds.
     */

    public void flush(long now) {
        flush(now, 0);
    }

    /**
     * Takes one batch under the party lock.
     * @param now The time in nanoseconds.
     * @param timer The scheduled generation, or zero for incoming movement.
     */

    private void flush(long now, int timer) {
        List<Parcel> parcels;

        synchronized (party) {
            // A timer owns this batch, or an old timer fired.
            if (waiting != timer) return;

            waiting = 0;
            List<Downlink> due = ledger.getDue(party);

            // An earlier flush took it along.
            if (due.isEmpty()) return;

            long left = flushedAt + RepeatConstants.JOIN_NANOS - now;

            // A sample alone goes at once. The clock may start below zero.
            if (timer == 0 && ledger.isJoined() && left > 0 && left <= RepeatConstants.JOIN_NANOS && wait(due, left)) return;

            parcels = new ArrayList<>(due.size());
            flushedAt = now;

            for (Downlink downlink : due)
                parcels.addAll(downlink.take(ledger.getReceipt(downlink.getRecipient()), generation, now));
        }

        // One that finds the socket full comes again like any lost one.
        for (Parcel parcel : parcels) parcel.send(party, now);
    }

    /**
     * Has the rest sent a moment later.
     * @param due The recipients with something new.
     * @param left Nanoseconds until then.
     * @return Whether it will be. Without any path over UDP nothing can be joined.
     */

    private boolean wait(List<Downlink> due, long left) {
        Channel udp = due.stream().map(downlink -> downlink.getLink().getPath()).filter(Objects::nonNull).findFirst().orElse(null);

        // Everything goes over TCP, where waiting saves nothing.
        if (udp == null) return false;

        int timer = generation;
        waiting = timer;
        udp.eventLoop().schedule(() -> flush(System.nanoTime(), timer), left, TimeUnit.NANOSECONDS);

        return true;
    }

    /**
     * @return The current movement generation, or zero while staging.
     */

    public int getGeneration() {
        synchronized (party) {
            return generation;
        }
    }
}
