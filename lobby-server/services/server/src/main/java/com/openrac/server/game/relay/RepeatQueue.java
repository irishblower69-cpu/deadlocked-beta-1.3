package com.openrac.server.game.relay;

import com.openrac.common.system.constants.NetworkConstants;
import com.openrac.server.system.constants.RepeatConstants;

import java.util.ArrayDeque;
import java.util.Iterator;
import java.util.List;
import java.util.function.Function;
import java.util.function.ToIntFunction;
import java.util.stream.Stream;

/**
 * One source's movement that one recipient has not confirmed. Each new sample takes the older ones
 * along, so the next datagram repairs what a lost one carried. On a long round trip most of that is
 * waste, so repeats past the first few draw from a budget. Only used under the party's lock.
 */

public final class RepeatQueue {
    private final ArrayDeque<RelayState.Delivery> samples = new ArrayDeque<>(); // Oldest first.
    private final LineLoad line; // The recipient's, for all sources together.
    private final int recipientBit;
    private int overTcp; // How many of the oldest went over TCP too.
    private int flushed; // Only this prefix can be repeats.
    private RelayState.Delivery highest; // The two local players can arrive out of order.
    private int reordered; // Only this prefix can contain late arrivals.
    private RelayState.Delivery sent; // Newer samples still await the next flush.
    private RelayState.Delivery copy; // The last one with a datagram of its own.
    private int ackGeneration; // The newest ack's stamp.
    private int ackSequence;
    private boolean answered; // Whether an ack moved on since the last sample.
    private long answerTime; // The first sample after that.
    private long lastArrival; // The newest copy may have given up its place.

    /**
     * Starts with nothing to repeat.
     * @param line How well the recipient's line carries what it gets.
     */

    public RepeatQueue(LineLoad line) {
        this(line, 0);
    }

    /**
     * @param line How well the recipient's line carries what it gets.
     * @param recipientBit The recipient's bit in each delivery, or zero without a downlink.
     */

    RepeatQueue(LineLoad line, int recipientBit) {
        this.line = line;
        this.recipientBit = recipientBit;
    }

    /**
     * Adds a new sample and gives up on those too old to repeat.
     * @param sample The sample.
     * @return Whether there was room to keep it.
     */

    boolean add(RelayState.Delivery sample) {
        lastArrival = sample.getTime();

        // With nothing to confirm the recipient has no answer to give.
        if (answered || samples.isEmpty()) answerTime = lastArrival;

        answered = false;
        removeParts(sample);

        // A delayed second seat must not lower the acknowledgment ceiling.
        if (highest == null || sample.compareStamp(highest) > 0) highest = sample;
        else reordered = samples.size() + 1;

        samples.add(sample);

        // Only copies can expire before their first send.
        while ((flushed > 0 || samples.getFirst().isCopy()) && lastArrival - samples.getFirst().getTime() > RepeatConstants.REPEAT_NANOS) removeOldest();

        // The count bounds what a silent recipient costs.
        if (samples.size() > NetworkConstants.MAX_BUNDLE_SAMPLES) trim(samples.size() - NetworkConstants.MAX_BUNDLE_SAMPLES, entry -> 1);

        return samples.getLast() == sample;
    }

    /**
     * Drops the parts of a movement packet that a new sample has all ticks of.
     * @param sample The new sample.
     */

    private void removeParts(RelayState.Delivery sample) {
        int index = samples.size();

        for (Iterator<RelayState.Delivery> newest = samples.descendingIterator(); newest.hasNext();) {
            RelayState.Delivery old = newest.next();

            index--;

            // Events and the other local player lie between.
            if (!old.isSamePlayer(sample)) continue;

            // Before the packet's own parts lies the packet before.
            if (!old.isReplacedBy(sample)) return;

            newest.remove();
            removed(index);
        }
    }

    /**
     * Forgets the samples a recipient has handled.
     * @param generation The newest one's generation.
     * @param sequence The newest one's sequence.
     * @param now The receive time in nanoseconds.
     */

    public void confirm(int generation, int sequence, long now) {
        // On a long way the sample it names can be gone already.
        boolean moved = generation != ackGeneration || sequence != ackSequence;

        answered |= moved;
        ackGeneration = generation;
        ackSequence = sequence;

        // Nobody can have handled what was never sent.
        if (samples.isEmpty() || reordered == 0 && samples.getLast().getAge(generation, sequence) > 0) return;

        int handled = samples.size();
        long after = now;
        boolean measured = false;

        for (Iterator<RelayState.Delivery> newest = samples.descendingIterator(); newest.hasNext(); handled--) {
            RelayState.Delivery sample = newest.next();

            // An older stamp can still await its first send.
            if (reordered > 0 && handled > flushed) continue;

            int age = sample.getAge(generation, sequence);

            // This one has not arrived.
            if (age < 0) {
                after = sample.getTime();
                continue;
            }

            // Only its own ack tells how long the way was.
            if (age == 0) {
                line.note(now - sample.getTime(), now);
                measured = true;
            }

            // Earlier arrivals may have later stamps.
            if (reordered > 0) {
                newest.remove();
                removed(handled - 1);
                continue;
            }

            // All before it have, also when it is gone itself.
            while (handled-- > 0) removeOldest();

            break;
        }

        // A full line answers after the sample was given up.
        if (moved && !measured) line.noteAtLeast(now - after, now);
    }

    /**
     * Decides whether a copy is worth a datagram, which takes all the repeats along.
     * @param sample The copy, which was just added.
     * @return Whether to send it now, or false to let the next datagram take it along.
     */

    boolean takeCopy(RelayState.Delivery sample) {
        // Several events of one moment need one datagram.
        if (copy != null && sample.getTime() - copy.getTime() < RepeatConstants.COPY_GAP_NANOS) return false;

        copy = sample;

        return true;
    }

    /**
     * Trims copies and repeats to fit, preserving every first transmission of movement.
     * @param room The bytes there are for samples and their lengths.
     * @param form Writes a sample as its reader wants it, or returns null for a full stamp sent alone.
     * @return Samples in order, possibly spanning multiple datagrams.
     */

    List<RelayState.Delivery> take(int room, Function<RelayState.Delivery, byte[]> form) {
        ToIntFunction<RelayState.Delivery> size = sample -> getSampleSize(form.apply(sample));
        int length = 0;

        for (RelayState.Delivery sample : samples) length += size.applyAsInt(sample);

        // Fresh movement can fill several packets after a hitch.
        if (length > room) trim(length - room, size);

        return flush(ordered(samples.size() - countAffordable(size)));
    }

    /**
     * Makes room by dropping the oldest copies first, then the oldest movement already sent.
     * @param excess How far the queue exceeds one bundle's limit.
     * @param cost How much each removal saves, in samples or bytes.
     */

    private void trim(int excess, ToIntFunction<RelayState.Delivery> cost) {
        int index = 0;

        for (Iterator<RelayState.Delivery> oldest = samples.iterator(); excess > 0 && samples.size() > 1 && oldest.hasNext();) {
            RelayState.Delivery sample = oldest.next();

            // Only events have another delivery over TCP.
            if (!sample.isCopy()) {
                index++;
                continue;
            }

            oldest.remove();
            removed(index);
            excess -= cost.applyAsInt(sample);
        }

        // A single oversized sample travels outside a bundle.
        while (excess > 0 && flushed > 0 && samples.size() > 1) excess -= cost.applyAsInt(removeOldest());
    }

    /**
     * Counts the samples for the next datagram and pays for the late repeats among them. Its reader
     * takes every sample before the ones it gets for handled, so there must be no gaps: only the
     * oldest can stay out.
     * @param size What a sample costs in the negotiated form.
     * @return How many of the newest go.
     */

    private int countAffordable(ToIntFunction<RelayState.Delivery> size) {
        int fresh = samples.size() - flushed;
        int count = 0;

        for (Iterator<RelayState.Delivery> newest = samples.descendingIterator(); newest.hasNext(); count++) {
            RelayState.Delivery sample = newest.next();

            // Several local players can share their first flush.
            if (count < fresh) {
                sample.markPending(recipientBit);
                continue;
            }

            // A repeat would only keep it full.
            if (line.isFull(lastArrival)) break;

            // Until now it is on its way.
            if (lastArrival - sample.getTime() < RepeatConstants.FREE_REPEAT_NANOS) continue;

            // By now it is confirmed, lost or on a long way.
            if (!line.takeLate(size.applyAsInt(sample), lastArrival)) break;
        }

        return count;
    }

    /**
     * Hands out the movement TCP has not had, as events go over TCP anyway. The samples stay for the
     * next bundle: when UDP is back, that overtakes what TCP still holds up. What a spare part has,
     * the next sample brings too, so it is not worth both ways.
     * @param only Whether the samples go over TCP alone.
     * @return The samples, oldest first.
     */

    List<RelayState.Delivery> takeForTcp(boolean only) {
        Stream<RelayState.Delivery> taken = ordered(overTcp).filter(sample -> !sample.isCopy() && (only || !sample.isSpare()));
        overTcp = samples.size();

        return flush(taken);
    }

    /**
     * Records what the recipient can now confirm.
     * @param selected The samples in wire order.
     * @return The samples to send.
     */

    private List<RelayState.Delivery> flush(Stream<RelayState.Delivery> selected) {
        List<RelayState.Delivery> taken = selected.toList();
        flushed = samples.size();

        // A discarded copy cannot advance the acknowledgment ceiling.
        if (!taken.isEmpty() && (sent == null || taken.getLast().compareStamp(sent) > 0)) sent = taken.getLast();

        return taken;
    }

    /**
     * Gives up on the oldest sample, or sees it confirmed.
     * @return The sample.
     */

    private RelayState.Delivery removeOldest() {
        removed(0);
        return samples.removeFirst();
    }

    /**
     * Adjusts the arrival counts after a removal.
     * @param index The sample's position, oldest first.
     */

    private void removed(int index) {
        if (index < flushed) flushed--;
        if (index < overTcp) overTcp--;
        if (index < reordered) reordered--;
    }

    /**
     * @param sample A sample in the negotiated form, or null for a full stamp sent alone.
     * @return The space to reserve in the bundle.
     */

    static int getSampleSize(byte[] sample) {
        // A distant generation needs a datagram of its own.
        return sample == null ? NetworkConstants.MAX_BUNDLE_BYTES : Short.BYTES + sample.length;
    }

    /**
     * @param ack What the recipient says it handled.
     * @return Whether the stamp advances the last answer without passing the last flush.
     */

    boolean canConfirm(StateBundle.Ack ack) {
        // The next flush may still be waiting for more players.
        if (sent == null || !sent.covers(ack)) return false;

        // Reordered datagrams must not restart the wait for an answer.
        if (ackGeneration == 0) return true;

        return ack.generation() == ackGeneration ? ack.sequence() - ackSequence > 0 : ack.generation() - ackGeneration > 0;
    }

    /**
     * Tells a UDP path that may just have died, long before its probes do.
     * @return Whether no ack has moved on for a while, so that the samples should go over TCP too.
     */

    boolean isUnanswered() {
        return lastArrival - answerTime >= RepeatConstants.UNANSWERED_NANOS;
    }

    /**
     * @param skip How many arrivals to leave out.
     * @return Selected samples in wire order.
     */

    private Stream<RelayState.Delivery> ordered(int skip) {
        Stream<RelayState.Delivery> selected = samples.stream().skip(skip);

        return reordered > 0 ? selected.sorted(RelayState.Delivery::compareStamp) : selected;
    }

    /**
     * @return How many samples wait for a confirmation.
     */

    public int getSize() {
        return samples.size();
    }
}
