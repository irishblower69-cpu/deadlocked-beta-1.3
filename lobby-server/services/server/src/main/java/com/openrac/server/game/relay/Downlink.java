package com.openrac.server.game.relay;

import com.openrac.common.net.limits.RateLimit;
import com.openrac.common.net.packets.Opcodes;
import com.openrac.common.system.constants.NetworkConstants;
import com.openrac.server.game.party.Party;
import com.openrac.server.game.session.Session;
import com.openrac.server.game.session.SessionMetrics.Counter;
import com.openrac.server.net.datagrams.SecureLink;
import com.openrac.server.system.constants.RepeatConstants;

import java.util.ArrayList;
import java.util.HashMap;
import java.util.LinkedHashSet;
import java.util.List;
import java.util.Map;
import java.util.Set;
import java.util.function.Function;

/**
 * What one recipient has yet to confirm over one link, and what came for it since its last
 * datagram. Samples of several players share a datagram, which costs one header and one write.
 * Only used under the party's own lock.
 */

public final class Downlink {
    private final Session recipient;
    private final SecureLink link;
    private final int recipientBit;
    private volatile boolean retired; // Checked again outside the party lock.
    private final LineLoad line = new LineLoad(new RateLimit(RepeatConstants.LATE_REPEAT_BURST, RepeatConstants.LATE_REPEAT_PER_SECOND));

    private final Map<Integer, RepeatQueue> queues = new HashMap<>(); // By the source's session id.
    private final Set<Integer> pending = new LinkedHashSet<>(); // The samples of one source go together.

    private int wanted = -1; // A bit for each seat.
    private int wantedGeneration;
    private int wantedSequence;
    private long wantedAt; // When the recipient last said so.

    /**
     * @param recipient The member it leads to.
     * @param link Its secure link, whose client reads repeats.
     */

    public Downlink(Session recipient, SecureLink link) {
        this.recipient = recipient;
        this.link = link;

        Party party = recipient.getParty();
        // A seat stays with its member until this downlink retires.
        recipientBit = party == null ? 0 : 1 << party.getSlot(recipient);
    }

    /**
     * Keeps a sample for the next datagram and until it is confirmed.
     * @param sample The newest sample of its source.
     */

    public void add(RelayState.Delivery sample) {
        // An away receiver's connection dropped and its slot waits.
        if (recipient.isAway()) {
            sample.drop(recipient);
            return;
        }

        int source = sample.getSource();
        RepeatQueue queue = getQueue(source);

        // Movement can already occupy every slot a copy could take.
        if (!queue.add(sample)) return;

        // Every datagram takes the repeats along, which is much for one copy.
        if (!sample.isCopy() || queue.takeCopy(sample)) pending.add(source);
    }

    /**
     * Forgets the samples the recipient has handled.
     * @param acks What it handled, by source.
     * @param now The receive time in nanoseconds.
     */

    public void confirm(List<StateBundle.Ack> acks, long now) {
        for (StateBundle.Ack ack : acks) {
            RepeatQueue queue = queues.get(ack.source());

            // The source may have left meanwhile.
            if (queue == null) continue;

            // Acknowledgments cannot cover samples still waiting for their first flush.
            if (queue.canConfirm(ack)) queue.confirm(ack.generation(), ack.sequence(), now);
        }
    }

    /**
     * Forgets a source that left.
     * @param source Its session id.
     */

    public void remove(int source) {
        queues.remove(source);
        pending.remove(source);
    }

    /**
     * Takes what is due: the datagrams with everything new and the repeats of its sources. What the
     * path over UDP cannot take goes over TCP at once.
     * @param receipt The recipient's own ack, or null for none.
     * @param generation The generation most recently announced to the recipient.
     * @param now The time in nanoseconds.
     * @return The datagrams to send, none without a proven path.
     */

    public List<Parcel> take(StateBundle.Ack receipt, int generation, long now) {
        // Without a proven path no datagram has to be built.
        boolean open = link.canSendState(now);
        // An unproven path needs TCP alone.
        List<Parcel> parcels = open ? pack(receipt, generation) : List.of();

        for (int source : pending) {
            RepeatQueue queue = queues.get(source);

            // The path may be gone, which probes notice only after two seconds.
            if (!open || queue.isUnanswered()) for (RelayState.Delivery sample : queue.takeForTcp(!open)) sample.sendFallback(recipient);
        }

        pending.clear();

        return parcels;
    }

    /**
     * Fills as few datagrams as the samples need.
     * @param receipt The recipient's own ack, or null for none.
     * @param generation The generation the recipient expands low bytes against.
     * @return Each datagram with the samples it carries.
     */

    private List<Parcel> pack(StateBundle.Ack receipt, int generation) {
        boolean compact = link.isCompact();
        // A compact ack must expand to its original generation.
        if (compact && receipt != null && !CompactBundle.fits(generation, receipt.generation())) receipt = null;

        List<Parcel> parcels = new ArrayList<>();
        List<RelayState.Delivery> deliveries = new ArrayList<>();
        List<byte[]> samples = new ArrayList<>();
        // An older game knows only the longer form.
        int room = NetworkConstants.MAX_BUNDLE_BYTES - (compact ? NetworkConstants.COMPACT_DOWN_HEADER : StateBundle.getOverhead(receipt != null));
        int left = room;
        // Each link negotiates its own sample format.
        Function<RelayState.Delivery, byte[]> form = compact ? sample -> shorten(sample, generation) : RelayState.Delivery::getBody;

        for (int source : pending) {
            RepeatQueue queue = queues.get(source);
            List<RelayState.Delivery> next = queue.take(room, form);
            int length = next.stream().map(form).mapToInt(RepeatQueue::getSampleSize).sum();

            // Keep a source together whenever it fits.
            if (length > left || samples.size() + next.size() > NetworkConstants.MAX_BUNDLE_SAMPLES) left = 0;

            for (RelayState.Delivery sample : next) {
                byte[] bytes = form.apply(sample);
                int size = RepeatQueue.getSampleSize(bytes);

                // One source's fresh samples can exceed either packet limit.
                if (size > left || samples.size() == NetworkConstants.MAX_BUNDLE_SAMPLES) {
                    // A large sample may need the first datagram alone.
                    if (!samples.isEmpty()) parcels.add(serialize(receipt, samples, deliveries));
                    samples.clear();
                    deliveries.clear();
                    left = room;
                }

                // Every reader of bundles also reads a single sample.
                if (size > room) parcels.add(new Parcel(this, sample.getBody(), List.of(sample)));
                else {
                    samples.add(bytes);
                    deliveries.add(sample);
                    left -= size;
                }
            }
        }

        // The last one is seldom full.
        if (!samples.isEmpty()) parcels.add(serialize(receipt, samples, deliveries));

        return parcels;
    }

    /**
     * @param sample The sample to send.
     * @param generation The generation the recipient expands low bytes against.
     * @return The short form, or null when the stamp must travel alone.
     */

    private static byte[] shorten(RelayState.Delivery sample, int generation) {
        // A compact stamp must expand to its original generation.
        return CompactBundle.fits(generation, sample.getGeneration()) ? sample.getCompact() : null;
    }

    /**
     * @param source The source's session id.
     * @return What the recipient has yet to confirm of it.
     */

    private RepeatQueue getQueue(int source) {
        // What TCP takes is counted there.
        return queues.computeIfAbsent(source, key -> new RepeatQueue(line, recipientBit));
    }

    /**
     * @param seat Another player's seat.
     * @param generation The current roster.
     * @param now The time in nanoseconds.
     * @return Whether the recipient wants that player's movement at the full rate.
     */

    public boolean isWanted(int seat, int generation, long now) {
        // A list that stopped coming says nothing about now.
        return generation != wantedGeneration || now - wantedAt >= RepeatConstants.WANTED_NANOS || (wanted & 1 << seat) != 0;
    }

    /**
     * @param now The time in nanoseconds.
     * @return Whether the line should get only the samples it needs.
     */

    public boolean isCrowded(long now) {
        return line.isCrowded(now);
    }

    /**
     * @param now The time in nanoseconds.
     * @return Whether the line should get whole packets alone.
     */

    public boolean isFull(long now) {
        return line.isFull(now);
    }

    /**
     * Cancels datagrams awaiting encryption after this membership ends.
     */

    public void retire() {
        retired = true;
    }

    /**
     * @param party The party sending this movement.
     * @return Whether this membership and its link still carry movement.
     */

    public boolean isCurrent(Party party) {
        return !retired && recipient.getParty() == party && !recipient.isAway() && link == recipient.getDatagrams().getSecure();
    }

    /**
     * @param party The party sending this movement.
     * @return Whether anything awaits this link.
     */

    public boolean isDue(Party party) {
        return !pending.isEmpty() && isCurrent(party);
    }

    /**
     * @return The link it was made for.
     */

    public SecureLink getLink() {
        return link;
    }

    /**
     * @return The member it leads to.
     */

    public Session getRecipient() {
        return recipient;
    }

    /**
     * @param wanted A bit for each seat whose movement is to come at the full rate.
     * @param generation The roster the list describes.
     * @param sequence The newest sample accompanying the list.
     * @param now The time in nanoseconds.
     */

    public void setWanted(int wanted, int generation, int sequence, long now) {
        // Reordered datagrams must not renew an older list.
        if (generation == wantedGeneration && sequence - wantedSequence <= 0) return;

        this.wanted = wanted;
        wantedGeneration = generation;
        wantedSequence = sequence;
        wantedAt = now;
    }

    /**
     * @param receipt The recipient's own ack, or null for none.
     * @param samples The samples as the recipient reads them.
     * @param deliveries The deliveries those samples belong to.
     * @return A datagram ready to send.
     */

    private Parcel serialize(StateBundle.Ack receipt, List<byte[]> samples, List<RelayState.Delivery> deliveries) {
        // Older games cannot read the short form.
        byte[] body = link.isCompact() ? CompactBundle.serialize(receipt, samples) : StateBundle.serialize(receipt, samples);

        return new Parcel(this, body, List.copyOf(deliveries));
    }

    /**
     * A datagram that is ready to be encrypted.
     * @param downlink Whom it is for.
     * @param body What it holds.
     * @param samples The samples in this datagram alone.
     */

    public record Parcel(Downlink downlink, byte[] body, List<RelayState.Delivery> samples) {
        /**
         * Sends and counts one datagram outside the party lock.
         * @param party The party sending the movement.
         * @param now The time in nanoseconds.
         */

        public void send(Party party, long now) {
            // A retired link or a full socket may refuse this datagram.
            if (!downlink.isCurrent(party) || !downlink.link.send(Opcodes.Datagram.STATE, this::body, now)) return;

            downlink.recipient.getMetrics().count(Counter.DATAGRAMS);
            for (RelayState.Delivery sample : samples) sample.noteSent(downlink.recipient, downlink.recipientBit);
        }
    }
}
