package com.openrac.server.game.campaign;

import org.junit.jupiter.api.Assertions;
import org.junit.jupiter.api.DisplayName;
import org.junit.jupiter.api.Nested;
import org.junit.jupiter.api.Test;

import com.openrac.common.net.packets.Packets;
import com.openrac.common.net.packets.model.InputBuffer;
import com.openrac.common.net.packets.model.relay.RelayKind;
import com.openrac.common.net.packets.values.Participation;
import com.openrac.common.system.constants.CampaignConstants;
import com.openrac.common.system.constants.CapabilityConstants;
import com.openrac.server.SecureTestCase;
import com.openrac.server.controllers.ForwardController;
import com.openrac.server.controllers.RelayController;
import com.openrac.server.game.party.Party;
import com.openrac.server.game.rac4.ArenaRoom;
import com.openrac.server.game.relay.DropReason;
import com.openrac.server.game.relay.RelayFrame;
import com.openrac.server.game.relay.RelayStats;
import com.openrac.server.game.session.Session;
import com.openrac.server.game.session.SessionMetrics.Counter;
import com.openrac.server.system.constants.CampaignLimits;

import java.nio.ByteBuffer;
import java.util.Arrays;
import java.util.List;
import java.util.stream.Stream;

/**
 * Sends the messages of a campaign between its players, over both ways.
 */

@DisplayName("Campaign Relay")
class CampaignRelayTests extends SecureTestCase {
    private static final int EXTENSIONS = CapabilityConstants.EXT_SECURE_UDP | CapabilityConstants.EXT_RELAY_STATE | CapabilityConstants.EXT_CAMPAIGN;
    private static final int INPUT = 4; // The datagram's kind.

    /**
     * @param count How many play.
     * @return Players of one campaign, the host first, whose UDP is not open yet.
     */

    private List<SecurePeer> createPlayers(int count) {
        return createPlayers(count, CampaignConstants.FAMILY);
    }

    /**
     * @return A player who negotiated campaign input.
     */

    private SecurePeer createPlayer() {
        return new SecurePeer(EXTENSIONS, channel -> {
            Session session = new Session(channel, "test", false, true, true);

            session.getClient().play("rac4-online-1");

            return session;
        });
    }

    /**
     * @param count How many play.
     * @param family The room's family.
     * @return The players, starting with their host.
     */

    private List<SecurePeer> createPlayers(int count, String family) {
        List<SecurePeer> peers = Stream.generate(this::createPlayer).limit(count).toList();
        Party party = new Party("ROOM", peers.getFirst().session, "", family, Math.max(2, count));

        for (SecurePeer peer : peers) {
            peer.session.setParty(party);

            // The host is in it already.
            if (peer == peers.getFirst()) continue;

            party.add(peer.session);
            party.admit(peer.session);
        }

        return peers;
    }

    /**
     * Relays a message over TCP.
     * @param peer Who sends it.
     * @param target Whom it is for, 0 for everybody.
     * @param channel Its channel.
     * @param size Its bytes.
     */

    private static void send(SecurePeer peer, int target, int channel, int size) {
        ByteBuffer payload = ByteBuffer.allocate(Integer.BYTES + 3 + size).putInt(target).put((byte) 1).put((byte) 2).put((byte) channel);

        RelayController.relay(null, peer.session, new InputBuffer(payload.array()));
        peer.tcp.runPendingTasks();
    }

    /**
     * @param peer A player.
     * @return How many relayed frames came over TCP since the last time.
     */

    private static int count(SecurePeer peer) {
        int count = 0;

        for (peer.tcp.runPendingTasks(); peer.tcp.outboundMessages().peek() != null; count++) peer.packet(Packets.RELAY);

        return count;
    }

    @Nested
    @DisplayName("Input Tests")
    class InputTests {
        @Test
        @DisplayName("Input reaches the three others by UDP, and by TCP whom UDP does not")
        void testInput() throws Exception {
            List<SecurePeer> peers = createPlayers(4);
            byte[] message = new byte[CampaignConstants.MAX_INPUT_BYTES];

            Arrays.fill(message, (byte) 7);

            for (SecurePeer peer : peers.subList(0, 3)) openPath(peer);

            peers.getFirst().send(peers.getFirst().seal(INPUT, 1, message));

            for (SecurePeer peer : peers.subList(1, 3)) {
                ByteBuffer body = ByteBuffer.wrap(peer.read(INPUT));

                Assertions.assertEquals(peers.getFirst().id, body.getInt());
                Assertions.assertArrayEquals(message, Arrays.copyOfRange(body.array(), Integer.BYTES, body.capacity()));
                Assertions.assertEquals(0, count(peer));
            }

            // The last one has no UDP yet.
            byte[] frame = peers.getLast().packet(Packets.RELAY);

            Assertions.assertArrayEquals(message, Arrays.copyOfRange(frame, frame.length - message.length, frame.length));
            Assertions.assertNull(udp.readOutbound());
        }

        @Test
        @DisplayName("Input sent over TCP goes on over UDP")
        void testMixed() throws Exception {
            List<SecurePeer> peers = createPlayers(2);

            openPath(peers.getLast());
            send(peers.getFirst(), 0, CampaignConstants.INPUT_CHANNEL, 20);

            Assertions.assertEquals(Integer.BYTES + 20, peers.getLast().read(INPUT).length);
            Assertions.assertEquals(0, count(peers.getLast()));
        }

        @Test
        @DisplayName("Input counts once per recipient and only the UDP recipient gets a datagram")
        void testInputCounters() throws Exception {
            List<SecurePeer> peers = createPlayers(3);
            SecurePeer member = peers.get(1);

            openPath(member);
            send(peers.getFirst(), 0, CampaignConstants.INPUT_CHANNEL, CampaignConstants.MIN_INPUT_BYTES);

            Assertions.assertNotNull(member.read(INPUT));
            Assertions.assertEquals(0, count(member));
            Assertions.assertEquals(1, count(peers.getLast()));
            Assertions.assertEquals(1, member.session.getMetrics().getCount(Counter.DATAGRAMS));
            Assertions.assertEquals(0, peers.getLast().session.getMetrics().getCount(Counter.DATAGRAMS));

            for (SecurePeer peer : peers.subList(1, 3)) {
                RelayStats.Counts counts = peer.session.getRelay().getStats().take();
                Assertions.assertEquals(1, counts.framesOut());
                Assertions.assertEquals(CampaignConstants.HEADER_BYTES + CampaignConstants.MIN_INPUT_BYTES, counts.bytesOut());
                Assertions.assertEquals(1, peer.session.getRelay().getStats().getTotalOut());
            }
        }

        @Test
        @DisplayName("Datagrams of another size, or from a player without the campaign, go nowhere")
        void testRefusedDatagrams() throws Exception {
            List<SecurePeer> peers = createPlayers(2);
            SecurePeer other = new SecurePeer(EXTENSIONS & ~CapabilityConstants.EXT_CAMPAIGN);

            for (SecurePeer peer : peers) openPath(peer);

            openPath(other);
            other.send(other.seal(INPUT, 1, new byte[20]));
            peers.getFirst().send(peers.getFirst().seal(INPUT, 1, new byte[15]));
            peers.getFirst().send(peers.getFirst().seal(INPUT, 2, new byte[421]));

            Assertions.assertNull(udp.readOutbound());
            Assertions.assertEquals(0, count(peers.getLast()));
        }

        @Test
        @DisplayName("Input racing a departure cannot reach the remaining players")
        void testDeparture() {
            List<SecurePeer> peers = createPlayers(2);
            Session sender = peers.getLast().session;
            Party party = sender.getParty();
            byte[] input = CampaignChannel.INPUT.wrap(new byte[16]);
            RelayFrame frame = new RelayFrame(sender, input);

            party.remove(sender, Participation.LEFT);
            Assertions.assertFalse(party.getRelay().relay(sender, 0, frame, input));
            Assertions.assertEquals(0, count(peers.getFirst()));
        }

        @Test
        @DisplayName("Whoever sends too fast loses input, not his connection")
        void testRate() {
            List<SecurePeer> peers = createPlayers(2);

            for (int i = 0; i < 400; i++) send(peers.getFirst(), 0, CampaignConstants.INPUT_CHANNEL, 16);

            int arrived = count(peers.getLast());

            Assertions.assertTrue(arrived >= 120 && arrived < 300, arrived + " arrived");
            Assertions.assertTrue(peers.getFirst().tcp.isActive());

            // The others have shares of their own.
            send(peers.getFirst(), 0, CampaignConstants.CONTROL_CHANNEL, 16);
            Assertions.assertEquals(1, count(peers.getLast()));
        }
    }

    @Nested
    @DisplayName("Message Tests")
    class MessageTests {
        @Test
        @DisplayName("Each channel has its sizes and its recipients")
        void testChannels() {
            List<SecurePeer> peers = createPlayers(3);
            int member = peers.getLast().id;

            check(peers, member, CampaignConstants.CONTROL_CHANNEL, 1_024, 0, 1);
            check(peers, 0, CampaignConstants.CONTROL_CHANNEL, 4, 1, 1);
            check(peers, member, CampaignConstants.STATE_CHANNEL, 4_096, 0, 1);

            check(peers, 0, CampaignConstants.CONTROL_CHANNEL, 3, 0, 0);
            check(peers, 0, CampaignConstants.CONTROL_CHANNEL, 1_025, 0, 0);
            check(peers, 0, CampaignConstants.STATE_CHANNEL, 100, 0, 0);
            check(peers, member, CampaignConstants.STATE_CHANNEL, 4_097, 0, 0);
            check(peers, member, CampaignConstants.INPUT_CHANNEL, 20, 0, 0);

            // An arena's own channel means nothing here.
            check(peers, 0, 14, 40, 0, 0);
        }

        /**
         * @param peers Three players, of whom the first one sends.
         * @param target Whom it sends to, 0 for everybody.
         * @param channel The channel.
         * @param size The message's bytes.
         * @param second How many frames the second player gets.
         * @param third How many the third gets.
         */

        private void check(List<SecurePeer> peers, int target, int channel, int size, int second, int third) {
            send(peers.getFirst(), target, channel, size);
            Assertions.assertEquals(second, count(peers.get(1)), channel + " of " + size);
            Assertions.assertEquals(third, count(peers.get(2)), channel + " of " + size);
        }

        @Test
        @DisplayName("Oversized campaign messages count towards the shared flood limit")
        void testOversizedFlood() {
            List<SecurePeer> peers = createPlayers(2);
            SecurePeer sender = peers.getFirst();

            for (int i = 0; i < 64; i++) send(sender, peers.getLast().id, CampaignConstants.STATE_CHANNEL, 60_000);

            Assertions.assertTrue(sender.session.getRelay().getStats().getDrops(DropReason.SIZE) > 0);
            Assertions.assertTrue(sender.session.getRelay().getStats().getDrops(DropReason.FLOOD) > 0);
            Assertions.assertEquals(0, count(peers.getLast()));
        }

        @Test
        @DisplayName("Plain data and state cannot bypass Deadlocked's relay")
        void testPlainData() {
            for (String family : List.of(CampaignConstants.FAMILY, ArenaRoom.FAMILY)) {
                List<SecurePeer> peers = createPlayers(2, family);
                Session host = peers.getFirst().session;
                SecurePeer member = peers.getLast();

                ForwardController.forward(host, 0, new byte[4_097]);
                ForwardController.forwardState(udp, host, 0, new byte[16]);
                member.tcp.runPendingTasks();
                Assertions.assertNull(member.tcp.readOutbound());
                Assertions.assertNull(udp.readOutbound());
            }
        }

        @Test
        @DisplayName("A different family never receives a campaign memory transfer")
        void testOtherFamily() {
            List<SecurePeer> peers = createPlayers(2, "game-1");

            send(peers.getFirst(), peers.getLast().id, CampaignConstants.STATE_CHANNEL, 4_096);
            Assertions.assertEquals(0, count(peers.getLast()));
        }

        @Test
        @DisplayName("A truncated typed frame with no recipient needs no legacy copy")
        void testMissingTarget() {
            SecurePeer sender = createPlayers(1, ArenaRoom.FAMILY).getFirst();
            Session host = sender.session;
            byte[] data = {(byte) RelayKind.TYPED.ordinal()};

            Assertions.assertTrue(host.getParty().getRelay().relay(host, 0, new RelayFrame(host, data), data));
            Assertions.assertEquals(0, count(sender));
        }

        @Test
        @DisplayName("A host can send each guest the full initial share of state")
        void testConcurrentCopies() {
            List<SecurePeer> peers = createPlayers(CampaignConstants.MAX_PLAYERS);
            SecurePeer host = peers.getFirst();
            List<SecurePeer> guests = peers.subList(1, peers.size());

            // Guests answer the first piece and every seventh piece thereafter.
            for (int pieces : new int[] {24, 22, 21, 21, 9})
                for (SecurePeer guest : guests) checkPieces(host, guest, pieces);

            Assertions.assertEquals(0, host.session.getRelay().getStats().getDrops(DropReason.RATE));
            Assertions.assertEquals(0, host.session.getRelay().getStats().getDrops(DropReason.FLOOD));
        }

        @Test
        @DisplayName("A guest taking a vacated slot gets a full state allowance")
        void testReusedSlot() {
            List<SecurePeer> peers = createPlayers(3);
            SecurePeer host = peers.getFirst();
            SecurePeer guest = peers.getLast();
            SecurePeer replacement = createPlayer();
            Party party = host.session.getParty();
            int slot = party.getSlot(guest.session);
            int burst = CampaignLimits.STATE_BURST / CampaignConstants.MAX_STATE_BYTES;

            checkPieces(host, guest, burst);
            party.remove(guest.session, Participation.LEFT);
            guest.session.setParty(null);
            replacement.session.setParty(party);
            party.add(replacement.session);
            party.admit(replacement.session);

            Assertions.assertEquals(slot, party.getSlot(replacement.session));
            checkPieces(host, replacement, burst);
        }

        /**
         * @param host The player sending the state.
         * @param guest The recipient.
         * @param pieces How many full pieces should reach it.
         */

        private void checkPieces(SecurePeer host, SecurePeer guest, int pieces) {
            for (int i = 0; i < pieces; i++) send(host, guest.id, CampaignConstants.STATE_CHANNEL, CampaignConstants.MAX_STATE_BYTES);

            Assertions.assertEquals(pieces, count(guest));
        }

        @Test
        @DisplayName("One guest cannot spend another guest's state allowance")
        void testIndependentCopies() {
            List<SecurePeer> peers = createPlayers(CampaignConstants.MAX_PLAYERS);
            SecurePeer host = peers.getFirst();
            SecurePeer guest = peers.getLast();

            for (int i = 0; i < 200; i++) send(host, guest.id, CampaignConstants.STATE_CHANNEL, CampaignConstants.MAX_STATE_BYTES);

            Assertions.assertTrue(count(guest) < 200);
            Assertions.assertTrue(host.session.getRelay().getStats().getDrops(DropReason.RATE) > 0);
            send(host, peers.get(1).id, CampaignConstants.STATE_CHANNEL, CampaignConstants.MAX_STATE_BYTES);
            Assertions.assertEquals(1, count(peers.get(1)));
        }

        @Test
        @DisplayName("A copy of the memory stays within half a megabyte, and what does not fit is dropped")
        void testCopy() {
            List<SecurePeer> peers = createPlayers(2);
            int member = peers.getLast().id;
            int pieces = 0;

            for (int i = 0; i < 300; i++) {
                send(peers.getFirst(), member, CampaignConstants.STATE_CHANNEL, 4_096);
                pieces += count(peers.getLast());
            }

            Assertions.assertTrue(pieces >= 128 && pieces < 200, pieces + " arrived");
            Assertions.assertTrue(peers.getFirst().tcp.isActive());
        }
    }
}
