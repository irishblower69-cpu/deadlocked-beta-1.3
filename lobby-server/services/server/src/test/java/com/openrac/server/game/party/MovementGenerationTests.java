package com.openrac.server.game.party;

import org.junit.jupiter.api.Assertions;
import org.junit.jupiter.api.DisplayName;
import org.junit.jupiter.api.Test;

import com.openrac.common.net.packets.Packets;
import com.openrac.common.net.packets.model.party.MatchState;
import com.openrac.common.net.packets.values.Participation;
import com.openrac.server.game.relay.CompactBundle;
import com.openrac.server.game.relay.Downlink;
import com.openrac.server.game.relay.DropReason;
import com.openrac.server.game.relay.StateBundle;

import java.nio.ByteBuffer;
import java.util.List;

/**
 * A new roster or match starts the numbers over, and nothing of the old one counts.
 */

@DisplayName("Movement Generation Tests")
class MovementGenerationTests extends MovementTestCase {
    @Test
    @DisplayName("Other rooms cannot alias consecutive compact generations")
    void testSparseGenerations() {
        SecurePeer member = new SecurePeer(REPEATS);
        GenerationCounter counter = new GenerationCounter();
        MovementLedger ledger = new MovementLedger();
        int old = ledger.next(counter);
        ledger.begin(old, List.of(member.session));

        for (int i = 0; i < 255; i++) counter.next();
        int current = ledger.next(counter);
        ledger.begin(current, List.of(member.session));

        Assertions.assertNotEquals((byte) old, (byte) current);
        CompactBundle.Sample sample = new CompactBundle.Sample(0, old, 77, new byte[0]);
        CompactBundle bundle = new CompactBundle(old, -1, List.of(new CompactBundle.Ack(0, 77)), List.of(sample));
        StateBundle expanded = ledger.expand(member.session, bundle, seat -> member.session);
        Assertions.assertEquals(old, expanded.acks().getFirst().generation());
        Assertions.assertEquals(old, expanded.samples().getFirst().getGeneration());
    }

    @Test
    @DisplayName("Leaving and rejoining invalidates parcels already prepared for encryption")
    void testRetired() {
        SecurePeer member = new SecurePeer(REPEATS);
        start(new SecurePeer(REPEATS), member);
        Party party = member.session.getParty();
        MovementLedger ledger = new MovementLedger();
        ledger.begin(1, List.of(member.session));
        Downlink old = ledger.getDownlink(member.session, member.session.getDatagrams().getSecure());

        ledger.remove(member.session);
        ledger.begin(2, List.of(member.session));
        Downlink current = ledger.getDownlink(member.session, member.session.getDatagrams().getSecure());

        Assertions.assertFalse(old.isCurrent(party));
        Assertions.assertTrue(current.isCurrent(party));
        ledger.begin(0, List.of());
        Assertions.assertFalse(current.isCurrent(party));
    }

    @Test
    @DisplayName("Compact acknowledgments follow a sender without repeats through both wraps")
    void testPlainSourceAcks() {
        SecurePeer source = new SecurePeer(5);
        SecurePeer recipient = new SecurePeer(REPEATS);
        MovementLedger ledger = new MovementLedger();

        ledger.begin(1, List.of(source.session, recipient.session));
        for (int sequence : new int[] {32767, 32768, 65535, 65536, Integer.MAX_VALUE, Integer.MIN_VALUE, -1, 0}) {
            Assertions.assertTrue(ledger.accept(source.session, 1, sequence, 0));
            CompactBundle.Ack ack = new CompactBundle.Ack(0, Short.toUnsignedInt((short) sequence));
            CompactBundle bundle = new CompactBundle(1, -1, List.of(ack), List.of());

            Assertions.assertEquals(sequence, ledger.expand(recipient.session, bundle, seat -> source.session).acks().getFirst().sequence());
            Assertions.assertNull(ledger.getReceipt(source.session));
        }
    }

    @Test
    @DisplayName("A late confirmation belongs to the old occupant of a reused seat")
    void testReusedSeat() {
        SecurePeer host = new SecurePeer(REPEATS);
        SecurePeer leaver = new SecurePeer(REPEATS);
        SecurePeer newcomer = new SecurePeer(REPEATS);
        MovementLedger ledger = new MovementLedger();
        List<CompactBundle.Ack> acks = List.of(new CompactBundle.Ack(23, 1));

        ledger.begin(1, List.of(host.session, leaver.session));
        ledger.remove(leaver.session);
        ledger.begin(2, List.of(host.session, newcomer.session));

        CompactBundle.Sample sample = new CompactBundle.Sample(23, 1, 2, new byte[0]);
        CompactBundle old = new CompactBundle(1, -1, acks, List.of(sample));
        CompactBundle current = new CompactBundle(2, -1, acks, List.of());

        StateBundle expanded = ledger.expand(host.session, old, seat -> newcomer.session);
        Assertions.assertTrue(expanded.acks().isEmpty());
        Assertions.assertEquals(-1, ByteBuffer.wrap(expanded.samples().getFirst().body()).getInt(8));
        Assertions.assertEquals(List.of(new StateBundle.Ack(newcomer.id, 2, 1)), ledger.expand(host.session, current, seat -> newcomer.session).acks());
    }

    @Test
    @DisplayName("A join loses nothing that was on its way, except for older games")
    void testChange() throws Exception {
        SecurePeer host = new SecurePeer(REPEATS);
        SecurePeer member = new SecurePeer(REPEATS);
        SecurePeer legacy = new SecurePeer(0);
        int gen = start(host, member, legacy);
        byte[][] samples = createSamples(gen, 1, 2, 0);

        member.bind(1);
        send(member, samples[0]);
        host.packet(Packets.RELAY_STATE);
        legacy.packet(Packets.RELAY);

        host.session.getParty().changeHost(member.session);

        int next = ByteBuffer.wrap(host.packet(Packets.STATE_GENERATION)).getInt();

        send(member, samples);
        Assertions.assertArrayEquals(createMovement(gen, 2, member.id), host.packet(Packets.RELAY_STATE));
        Assertions.assertNull(legacy.tcp.readOutbound());

        // The first sample of the new generation retires the old one.
        send(member, samples[1], createMovement(next, 1, 0));
        Assertions.assertArrayEquals(createMovement(next, 1, member.id), host.packet(Packets.RELAY_STATE));
        legacy.packet(Packets.RELAY);
        send(member, createMovement(gen, 3, 0));
        Assertions.assertNull(host.tcp.readOutbound());
        Assertions.assertEquals(0, member.session.getRelay().getStats().take().getDropped());
    }

    @Test
    @DisplayName("A bundle may span two generations on the way down")
    void testDownlink() throws Exception {
        SecurePeer host = new SecurePeer(REPEATS);
        SecurePeer member = new SecurePeer(REPEATS);
        int gen = start(host, member);

        openPath(member);
        host.fallback(createMovement(gen, 7, member.id));
        read(member);
        host.session.getParty().changeHost(member.session);

        int next = ByteBuffer.wrap(member.packet(Packets.STATE_GENERATION)).getInt();

        host.fallback(createMovement(next, 1, member.id));

        Bundle bundle = read(member);

        Assertions.assertArrayEquals(createMovement(gen, 7, host.id), bundle.samples().getFirst());
        Assertions.assertArrayEquals(createMovement(next, 1, host.id), bundle.samples().getLast());
    }

    @Test
    @DisplayName("The end of a match and a leaver take their samples with them")
    void testEnd() throws Exception {
        SecurePeer host = new SecurePeer(5);
        SecurePeer member = new SecurePeer(REPEATS);
        SecurePeer other = new SecurePeer(5);
        int gen = start(host, member, other);
        Party party = host.session.getParty();

        openPath(member);
        other.fallback(createMovement(gen, 1, member.id));
        read(member);
        party.remove(other.session, Participation.LEFT);

        int next = ByteBuffer.wrap(member.packet(Packets.STATE_GENERATION)).getInt();

        host.fallback(createMovement(next, 1, member.id));
        Assertions.assertArrayEquals(new int[] {1}, read(member).sequences());

        party.setState(MatchState.STAGING, false);
        party.setState(MatchState.STARTED, false);
        host.packet(Packets.STATE_GENERATION);
        host.packet(Packets.STATE_GENERATION);
        host.packet(Packets.STATE_GENERATION);
        send(member, createMovement(next, 1, host.id), createMovement(next, 2, host.id));
        Assertions.assertNull(host.tcp.readOutbound());
        Assertions.assertEquals(1, member.session.getRelay().getStats().getDrops(DropReason.STALE));
    }
}
