package com.sunny.car;

import java.net.*;
import java.nio.charset.Charset;
import java.util.*;

/** Local play over the same Wi-Fi / phone hotspot / Bluetooth tethering (no internet). UDP only; the host relays everyone's car to everyone. Plain Java. */
final class LanPlay {
    static final int PORT = 47777, MAX = 6, NAME_MAX = 12;
    private static final String TAG = "HDL1";
    private static final Charset UTF = Charset.forName("UTF-8");
    private static final long TIMEOUT = 6000, SEEN_TTL = 3500, INVITE_TTL = 20000;

    static final class Player { int slot; String name = ""; int color; boolean ready, hasPose; float x, y, z, heading, pitch, speed; long seen; int seq; long fastAt; InetAddress addr; int port; String id = ""; int ping = -1; }
    /** another phone on the same Wi-Fi / hotspot */
    static final class Near { String id, name, av = "0"; int color; boolean busy, invited; InetAddress addr; int port; long seen; }
    /** one line of room chat (seq = order given by the host) */
    static final class Chat { int seq, slot; String name = "", text = ""; }
    static final class Invite { String id, name; InetAddress addr; int port; long seen; }

    volatile String myName; final String id = Long.toHexString(new Random().nextLong());
    volatile boolean hosting; volatile int mySlot = -1, map; volatile int color;
    volatile boolean started; volatile String error;
    private final Player[] players = new Player[MAX];
    private final Map<String, Near> near = new LinkedHashMap<>();
    private final Map<String, Long> invites = new HashMap<>();   // host: player id -> when I invited
    private Invite invite; private Invite accepted; private long acceptedAt, refusedAt; private String refused = "";
    private final float[] pose = new float[6]; private boolean hasPose;
    private volatile boolean running = true; private DatagramSocket sock;
    private InetAddress hostAddr; private int hostPort; private long hostSeen;
    /** the game fills in my car's CURRENT position (x, y, z, heading, pitch, speed) the moment a packet is sent: no 50 ms old copy */
    interface PoseSource { void get(float[] out); }
    volatile PoseSource poseSource; private int fseq;
    /** friends' cars go straight from the network thread into the game (no waiting for the 16 ms UI-thread loop, which also stalled whenever the UI thread was busy) */
    interface PeerSink { void set(float[] cars, int n); }
    volatile PeerSink peerSink; private volatile boolean dirty; private volatile int pingMs = -1;
    private void pushPeers() {
        final PeerSink sk = peerSink; if (sk == null) return;
        final float[] c = new float[(MAX - 1) * 8]; int k = 0;
        synchronized (this) { for (Player p : players) { if (p == null || p.slot == mySlot || !p.hasPose || k >= MAX - 1) continue; int o = k++ * 8; c[o] = p.slot; c[o + 1] = p.color; c[o + 2] = p.x; c[o + 3] = p.y; c[o + 4] = p.z; c[o + 5] = p.heading; c[o + 6] = p.pitch; c[o + 7] = p.speed; } }
        try { sk.set(c, k); } catch (Throwable t) { }
    }
    /** round-trip time in ms to the host (guest) or the slowest friend (host); -1 = not measured yet */
    synchronized int pingMs() { if (!hosting) return pingMs; int m = -1; for (Player p : players) if (p != null && p.slot != 0 && p.ping > m) m = p.ping; return m; }
    InetSocketAddress[] extra = new InetSocketAddress[0];        // tests only: more places to announce to

    /** the UDP socket (the game binds it to the Wi-Fi network, see MainActivity.bindLanNet) */
    DatagramSocket socket() { return sock; }

    private LanPlay(String name, int color) { myName = clean(name); this.color = color; }

    /** go online: visible to everyone on this network, can invite and be invited */
    static LanPlay open(String name, int color) throws SocketException { return open(name, color, new InetSocketAddress(PORT)); }
    static LanPlay open(String name, int color, InetSocketAddress bind) throws SocketException {
        LanPlay p = new LanPlay(name, color); p.sock = new DatagramSocket(null); p.sock.setReuseAddress(true); try { p.sock.setTrafficClass(0xB8); } catch (Throwable t) { } p.sock.bind(bind); try { p.sock.setBroadcast(true); p.sock.setSoTimeout(10); } catch (Throwable t) { } p.begin(); return p;   // short receive timeout: a blocked receive() used to hold the socket's lock, so send() / setBroadcast() / bindSocket() on other threads never ran (tx stayed 0)   // 0xB8 = DSCP EF: the Wi-Fi sends these packets first (low-latency queue)
    }

    /** change my name while online: the next broadcast / room snapshot carries it to the others */
    synchronized void setName(String name) { myName = clean(name); if (hosting && players[0] != null) players[0].name = myName; }
    boolean inRoom() { return mySlot >= 0; }
    /** tap on "+": I become the host (if I was not in a room yet) and that player gets the invitation */
    synchronized void invite(String who, int myMap) {
        if (mySlot > 0 || started) return;
        if (!hosting) { hosting = true; mySlot = 0; map = myMap; accepted = null; invite = null; Player me = new Player(); me.slot = 0; me.name = myName; me.color = color; me.id = id; players[0] = me; }
        invites.put(who, now());
    }
    synchronized Invite pendingInvite() { if (invite != null && now() - invite.seen > 2500) invite = null; return mySlot < 0 && accepted == null ? invite : null; }
    synchronized void accept(Invite i) { accepted = i; acceptedAt = now(); invite = null; error = null; }
    void decline(Invite i) { synchronized (this) { refused = i.id; refusedAt = now(); invite = null; } sendLater("D|" + id, i.addr, i.port); }
    /** leave the room but stay visible */
    void leave() {
        final List<Player> others = new ArrayList<>(); final boolean wasHost; final InetAddress h; final int hp;
        synchronized (this) {
            wasHost = hosting; h = hostAddr != null ? hostAddr : (accepted != null ? accepted.addr : null); hp = hostAddr != null ? hostPort : (accepted != null ? accepted.port : 0);
            if (wasHost) for (Player p : players) if (p != null && p.slot != 0) others.add(p);
            reset();
        }
        new Thread(new Runnable() { public void run() { if (wasHost) for (Player p : others) send("END", p.addr, p.port); else if (h != null) send("BYE|" + id, h, hp); } }).start();
    }
    // ---- room chat: everyone sends to the host ("CM"), the host numbers the lines and every player pulls what it is missing ("CQ" -> "CB"); the snapshot carries the newest number ----
    private final List<Chat> chat = new ArrayList<>(); private int chatSeq, hostChatSeq, msgCounter; private final Set<String> chatSeen = new HashSet<>();
    private int lastSeq() { return chat.isEmpty() ? 0 : chat.get(chat.size() - 1).seq; }
    private void addChat(int slot, String name, String text) { Chat c = new Chat(); c.seq = ++chatSeq; c.slot = slot; c.name = name; c.text = text; chat.add(c); if (chat.size() > 200) chat.remove(0); }
    synchronized List<Chat> chatLog() { return new ArrayList<>(chat); }
    /** say something in the room (host: added at once; guest: sent to the host a few times in case a packet is lost) */
    void say(String text) {
        text = text == null ? "" : text.replaceAll("[|\\n\\r]", " ").trim(); if (text.isEmpty()) return; if (text.length() > 120) text = text.substring(0, 120);
        final String m; final InetAddress h; final int hp;
        synchronized (this) { if (hosting) { addChat(0, myName, text); return; } if (mySlot <= 0 || hostAddr == null) return; m = "CM|" + id + "|" + (++msgCounter) + "|" + text; h = hostAddr; hp = hostPort; }
        new Thread(new Runnable() { public void run() { for (int i = 0; i < 3; i++) { send(m, h, hp); try { Thread.sleep(120); } catch (InterruptedException e) { return; } } } }).start();
    }
    private volatile boolean ready;
    /** a guest says "I am ready" (or takes it back) */
    void setReady(boolean r) { ready = r; }
    boolean isReady() { return ready; }
    /** the host can start only with at least one friend, and only when every friend is ready */
    synchronized boolean canStart() { if (!hosting) return false; int n = 0; for (int i = 1; i < MAX; i++) if (players[i] != null) { if (!players[i].ready) return false; n++; } return n > 0; }
    synchronized void start() { if (canStart()) started = true; }
    synchronized void setPose(float x, float y, float z, float h, float pitch, float speed) { pose[0] = x; pose[1] = y; pose[2] = z; pose[3] = h; pose[4] = pitch; pose[5] = speed; hasPose = true; }
    /** everyone in the room, me included */
    synchronized List<Player> players() { List<Player> l = new ArrayList<>(); for (Player p : players) if (p != null) l.add(p); return l; }
    /** everyone else who is online on this network */
    synchronized List<Near> nearby() {
        long t = now(); List<Near> l = new ArrayList<>();
        for (Iterator<Near> i = near.values().iterator(); i.hasNext(); ) { Near n = i.next(); if (t - n.seen > SEEN_TTL) { i.remove(); continue; } if (byId(n.id) != null) continue; n.invited = invites.containsKey(n.id); l.add(n); }
        return l;
    }

    void close() {
        if (!running) return; leave(); running = false;
        new Thread(new Runnable() { public void run() { try { Thread.sleep(200); } catch (InterruptedException e) { } sock.close(); } }).start();
    }

    // ---- voice chat: binary packets "HDV1" + sender slot + mu-law audio. A guest sends to the host, the host plays it and forwards it to every other guest; the host's own voice goes to every guest. ----
    interface VoiceSink { void onVoice(int slot, byte[] data, int off, int len); }
    volatile VoiceSink voiceSink;
    private void sendBytes(byte[] b, int n, InetAddress a, int port) { try { sock.send(new DatagramPacket(b, n, a, port)); } catch (Throwable t) { } }
    /** one 20 ms frame of my voice (called from the microphone thread) */
    void sendVoice(byte[] frame, int len) {
        final byte[] pkt = new byte[5 + len]; pkt[0] = 'H'; pkt[1] = 'D'; pkt[2] = 'V'; pkt[3] = '1'; System.arraycopy(frame, 0, pkt, 5, len);
        List<Player> to = null; InetAddress h = null; int hp = 0;
        synchronized (this) {
            if (mySlot < 0 || !running) return; pkt[4] = (byte) mySlot;
            if (hosting) { to = new ArrayList<>(); for (Player p : players) if (p != null && p.slot != 0 && p.addr != null) to.add(p); } else { h = hostAddr; hp = hostPort; }
        }
        if (to != null) { for (Player p : to) sendBytes(pkt, pkt.length, p.addr, p.port); } else if (h != null) sendBytes(pkt, pkt.length, h, hp);
    }
    private void voiceIn(byte[] b, int n, InetAddress from, int port) {
        int slot = b[4] & 0xFF; List<Player> relay = null;
        synchronized (this) {
            if (mySlot < 0) return;
            if (hosting) {
                Player src = null; for (Player p : players) if (p != null && p.slot != 0 && from.equals(p.addr) && port == p.port) src = p; if (src == null) return;   // only people in my room
                slot = src.slot; b[4] = (byte) slot; relay = new ArrayList<>(); for (Player p : players) if (p != null && p.slot != 0 && p.slot != slot && p.addr != null) relay.add(p);
            } else { if (hostAddr == null || !from.equals(hostAddr) || port != hostPort || slot == mySlot) return; }
        }
        if (relay != null) for (Player p : relay) sendBytes(b, n, p.addr, p.port);
        final VoiceSink s = voiceSink; if (s != null) s.onVoice(slot, b, 5, n - 5);
    }
    private void reset() { chat.clear(); chatSeq = 0; hostChatSeq = 0; chatSeen.clear(); hosting = false; mySlot = -1; started = false; hostAddr = null; accepted = null; invites.clear(); Arrays.fill(players, null); hasPose = false; ready = false; pingMs = -1; }

    private void begin() {
        Thread rx = new Thread(new Runnable() { public void run() {
            byte[] buf = new byte[1500];
            while (running) try { DatagramPacket d = new DatagramPacket(buf, buf.length); sock.receive(d); if (d.getLength() > 5 && buf[0] == 'H' && buf[1] == 'D' && buf[2] == 'V' && buf[3] == '1') { voiceIn(buf, d.getLength(), d.getAddress(), d.getPort()); continue; } handle(new String(d.getData(), 0, d.getLength(), UTF), d.getAddress(), d.getPort()); if (dirty) { dirty = false; if (started) pushPeers(); } }
            catch (Throwable t) { if (sock.isClosed()) return; }
        } });
        Thread tx = new Thread(new Runnable() { public void run() {
            int n = 0;
            while (running) { try { tick(n++); } catch (Throwable t) { } try { Thread.sleep(50); } catch (InterruptedException e) { return; } }
        } });
        // v: FAST LANE while the game runs: my car's pose goes out every ~16 ms (60 per second, was 20), taken fresh at the moment of sending. A guest sends it to the host, and the host forwards it to the
        // other guests AT ONCE when it arrives (no waiting for the next 50 ms tick) = one hop, about one frame of delay. The 20 Hz snapshot stays for names / ready / chat, but never overwrites a newer fast pose.
        Thread fx = new Thread(new Runnable() { public void run() {
            while (running) { try { fast(); } catch (Throwable t) { } try { Thread.sleep(16); } catch (InterruptedException e) { return; } }
        } });
        rx.setPriority(Thread.MAX_PRIORITY); fx.setPriority(Thread.MAX_PRIORITY);
        fx.setDaemon(true); rx.setDaemon(true); tx.setDaemon(true); rx.start(); tx.start(); fx.start();
    }

    private void tick(int n) {
        long t = now();
        final boolean inGame = started && mySlot >= 0;   // while driving: NO discovery traffic any more (the broadcast + 64-address sweep every 0.7 s made bursts that spiked the ping)
        if (inGame) pushPeers();
        if (n % 10 == 5) pingAll();
        if (!inGame && n % 14 == 0) broadcast("H|" + id + "|" + myName + "|" + color + "|" + (started || (mySlot > 0) ? 1 : 0) + "|" + myAvHash);
        if (!inGame && n % 12 == 6) askAvatars();
        if (hosting) {
            List<Player> all; String snap; final List<Near> ask = new ArrayList<>();
            synchronized (this) {
                for (int i = 1; i < MAX; i++) if (players[i] != null && t - players[i].seen > TIMEOUT) players[i] = null;
                for (Iterator<Map.Entry<String, Long>> i = invites.entrySet().iterator(); i.hasNext(); ) { Map.Entry<String, Long> e = i.next(); if (t - e.getValue() > INVITE_TTL) { i.remove(); continue; } Near q = near.get(e.getKey()); if (q != null) ask.add(q); }
                Player me = players[0]; me.color = color; if (hasPose) copyPose(me);
                StringBuilder s = new StringBuilder("S|").append(started ? 1 : 0).append('|').append(map);
                for (Player p : players) if (p != null) s.append('|').append(p.slot).append(',').append(p.name).append(',').append(p.color).append(',').append(poseText(p)).append(',').append(p.ready ? 1 : 0).append(',').append(p.id);
                s.append("|K,").append(chatSeq); snap = s.toString(); all = players();
            }
            if (!inGame || n % 4 == 0) for (Player p : all) if (p.slot != 0) send(snap, p.addr, p.port);   // in game the fast lane carries the cars: the full snapshot only 5x per second
            if (n % 8 == 0) for (Near q : ask) send("I|" + id + "|" + myName, q.addr, q.port);
            return;
        }
        if (mySlot >= 0) {
            if (t - hostSeen > TIMEOUT) { lost("Lost connection to the host"); return; }
            String m, cq = null; InetAddress h; int hp; synchronized (this) { Player p = new Player(); if (hasPose) copyPose(p); if (n % 2 == 0 && hostChatSeq > lastSeq()) cq = "CQ|" + id + "|" + lastSeq(); m = "P|" + id + "|" + color + "|" + poseText(p) + "|" + (ready ? 1 : 0) + "|" + fseq; h = hostAddr; hp = hostPort; }
            if (h != null && (!inGame || n % 10 == 0)) { send(m, h, hp); if (cq != null) send(cq, h, hp); } return;
        }
        Invite a; synchronized (this) { a = accepted; if (a != null && t - acceptedAt > 6000) { accepted = null; error = "Could not join the room"; a = null; } }
        if (a != null && n % 6 == 0) send("A|" + id + "|" + myName + "|" + color, a.addr, a.port);
    }

    private void pingAll() {
        final List<Player> to = new ArrayList<>(); InetAddress h = null; int hp = 0;
        synchronized (this) { if (hosting) { for (Player p : players) if (p != null && p.slot != 0 && p.addr != null) to.add(p); } else if (mySlot > 0 && hostAddr != null) { h = hostAddr; hp = hostPort; } }
        final String m = "PI|" + now(); for (Player p : to) send(m, p.addr, p.port); if (h != null) send(m, h, hp);
    }

    private void fast() {
        if (!started || mySlot < 0) return;
        final PoseSource ps = poseSource; if (ps != null) { final float[] q = new float[6]; ps.get(q); if (q[0] == 0f && q[1] == 0f && q[2] == 0f && q[5] == 0f) return; setPose(q[0], q[1], q[2], q[3], q[4], q[5]); }
        String m; InetAddress h = null; int hp = 0; List<Player> to = null;
        synchronized (this) {
            if (!hasPose) return; final int sq = ++fseq; Player me = new Player(); copyPose(me);
            if (hosting) { m = "F|0|" + sq + "|" + poseText(me); to = new ArrayList<>(); for (Player p : players) if (p != null && p.slot != 0 && p.addr != null) to.add(p); }
            else { m = "P|" + id + "|" + color + "|" + poseText(me) + "|" + (ready ? 1 : 0) + "|" + sq; h = hostAddr; hp = hostPort; }
        }
        if (to != null) { for (Player p : to) send(m, p.addr, p.port); } else if (h != null) send(m, h, hp);
    }

    private synchronized void lost(String why) { error = why; reset(); }

    private void handle(String msg, InetAddress from, int port) {
        dbgRx++; dbgFrom = String.valueOf(from.getHostAddress());
        if (!msg.startsWith(TAG + "|")) return;
        String[] f = msg.substring(TAG.length() + 1).split("\\|");
        if (f[0].equals("AQ") && f.length >= 3) { for (String c : avatarChunks(f[2])) send(c, from, port); return; }   // someone asks for my profile picture
        if (f[0].equals("AD") && f.length >= 6) { gotChunk(f); return; }
        if (f[0].equals("PI") && f.length >= 2) { send("PO|" + f[1], from, port); return; }   // ping: answer at once
        if (f[0].equals("PO") && f.length >= 2) { try { final int rtt = (int) Math.max(0L, now() - Long.parseLong(f[1]));
            synchronized (this) { if (hosting) { for (Player p : players) if (p != null && p.slot != 0 && from.equals(p.addr) && port == p.port) p.ping = p.ping < 0 ? rtt : (p.ping * 3 + rtt) / 4; } else if (from.equals(hostAddr) && port == hostPort) pingMs = pingMs < 0 ? rtt : (pingMs * 3 + rtt) / 4; } } catch (Throwable t) { } return; }                                          // a piece of someone's profile picture
        String reply = null; List<String> multi = null, relay = null; List<Player> relayTo = null;
        synchronized (this) {
            if (f[0].equals("H") && f.length >= 5) {
                if (f[1].equals(id)) return;
                Near q = near.get(f[1]); if (q == null) { q = new Near(); q.id = f[1]; near.put(q.id, q); }
                q.name = clean(f[2]); q.color = Integer.parseInt(f[3]); q.busy = f[4].equals("1"); q.av = f.length >= 6 ? f[5] : "0"; avWant.put(q.id, q.av); if (q.av.equals("0")) { avDone.remove(q.id); avDoneHash.remove(q.id); avPart.remove(q.id); } q.addr = from; q.port = port; q.seen = now();
                if (hosting) { Player r = byId(f[1]); if (r != null && r.slot != 0) r.name = q.name; }   // a friend in my room changed the name
            } else if (hosting) {
                if (f[0].equals("A") && f.length >= 4) {
                    Player p = byId(f[1]); boolean asked = invites.containsKey(f[1]);
                    for (int i = 1; p == null && asked && i < MAX; i++) if (players[i] == null) { p = players[i] = new Player(); p.slot = i; p.id = f[1]; }
                    if (p == null) reply = asked ? "FULL" : "END";
                    else { invites.remove(f[1]); p.name = clean(f[2]); p.color = Integer.parseInt(f[3]); p.addr = from; p.port = port; p.seen = now(); reply = "OK|" + p.slot + "|" + map; }
                } else if (f[0].equals("D") && f.length >= 2) { if (invites.remove(f[1]) != null) { Near q = near.get(f[1]); if (q != null) error = q.name + " declined your invitation"; } }
                else if (f[0].equals("P") && f.length >= 4) {
                    Player p = byId(f[1]);
                    if (p != null && p.slot != 0) {
                        final int sq = f.length >= 6 ? Integer.parseInt(f[5]) : -1; final boolean newer = sq < 0 || sq > p.seq || p.seq - sq > 1000;   // an old packet that arrives late never moves the car back
                        p.color = Integer.parseInt(f[2]); if (newer) { readPose(p, f[3].split(","), 0); dirty = true; if (sq >= 0) { p.seq = sq; p.fastAt = now(); } } p.ready = f.length >= 5 && f[4].equals("1"); p.addr = from; p.port = port; p.seen = now();
                        if (newer && sq >= 0 && started) { relay = new ArrayList<>(); relay.add("F|" + p.slot + "|" + sq + "|" + f[3]); relayTo = new ArrayList<>(); for (Player o : players) if (o != null && o.slot != 0 && o != p && o.addr != null) relayTo.add(o); }   // forward to the other guests right now
                    }
                } else if (f[0].equals("BYE") && f.length >= 2) { Player p = byId(f[1]); if (p != null && p.slot != 0) players[p.slot] = null; }
                else if (f[0].equals("CM") && f.length >= 4) { Player p = byId(f[1]); if (p != null && p.slot != 0 && chatSeen.add(f[1] + ":" + f[2])) addChat(p.slot, p.name, f[3]); }
                else if (f[0].equals("CQ") && f.length >= 3) { int have = Integer.parseInt(f[2]); multi = new ArrayList<>(); for (Chat c : chat) if (c.seq > have && multi.size() < 8) multi.add("CB|" + c.seq + "|" + c.slot + "|" + c.name + "|" + c.text); }
            } else if (mySlot < 0) {
                if (f[0].equals("I") && f.length >= 3) {
                    if (accepted == null && !(f[1].equals(refused) && now() - refusedAt < INVITE_TTL + 1000)) { if (invite == null || invite.id.equals(f[1])) { Invite i = new Invite(); i.id = f[1]; i.name = clean(f[2]); i.addr = from; i.port = port; i.seen = now(); invite = i; } }
                } else if (accepted != null && from.equals(accepted.addr) && port == accepted.port) {
                    if (f[0].equals("OK") && f.length >= 3) { mySlot = Integer.parseInt(f[1]); map = Integer.parseInt(f[2]); hostAddr = from; hostPort = port; hostSeen = now(); accepted = null; }
                    else if (f[0].equals("FULL")) { accepted = null; error = "Room full (6/6)"; }
                    else if (f[0].equals("END")) { accepted = null; error = "This room no longer exists"; }
                }
            } else if (from.equals(hostAddr) && port == hostPort) {
                if (f[0].equals("END")) lost("The host closed the room");
                else if (f[0].equals("CB") && f.length >= 5) { int sq = Integer.parseInt(f[1]); if (chat.isEmpty() || sq == lastSeq() + 1) { Chat c = new Chat(); c.seq = sq; c.slot = Integer.parseInt(f[2]); c.name = f[3]; c.text = f[4]; chat.add(c); if (chat.size() > 200) chat.remove(0); } }
                else if (f[0].equals("F") && f.length >= 4) {
                    hostSeen = now(); final int sl = Integer.parseInt(f[1]), sq = Integer.parseInt(f[2]);
                    if (sl >= 0 && sl < MAX && sl != mySlot && players[sl] != null) { Player p = players[sl]; if (sq > p.seq || p.seq - sq > 1000) { readPose(p, f[3].split(","), 0); p.seq = sq; p.fastAt = now(); dirty = true; } }
                }
                else if (f[0].equals("S") && f.length >= 3) {
                    hostSeen = now(); map = Integer.parseInt(f[2]);
                    Player[] next = new Player[MAX];
                    for (int i = 3; i < f.length; i++) { String[] v = f[i].split(","); if (v[0].equals("K") && v.length >= 2) { hostChatSeq = Integer.parseInt(v[1]); continue; } if (v.length < 11) continue; Player p = new Player(); p.slot = Integer.parseInt(v[0]); if (p.slot < 0 || p.slot >= MAX) continue; p.name = v[1]; p.color = Integer.parseInt(v[2]); readPose(p, v, 3); p.ready = v[10].equals("1"); if (v.length >= 12) p.id = v[11];
                        final Player old = players[p.slot]; if (old != null && old.id.equals(p.id) && now() - old.fastAt < 400) { p.hasPose = old.hasPose; p.x = old.x; p.y = old.y; p.z = old.z; p.heading = old.heading; p.pitch = old.pitch; p.speed = old.speed; p.seq = old.seq; p.fastAt = old.fastAt; }   // keep the newer fast pose
                        next[p.slot] = p; }
                    System.arraycopy(next, 0, players, 0, MAX); started = f[1].equals("1"); dirty = true;
                }
            }
        }
        if (reply != null) send(reply, from, port);
        if (multi != null) for (String c : multi) send(c, from, port);
        if (relay != null && relayTo != null) for (Player o : relayTo) send(relay.get(0), o.addr, o.port);
    }

    // ---- profile pictures: a small JPEG (a few KB) is announced by its hash in the "H" broadcast; whoever lacks it asks ("AQ") and gets it back in numbered pieces ("AD") ----
    private static final int CHUNK = 560;
    private byte[] myAvatar; private volatile String myAvHash = "0";
    private final Map<String, byte[]> avDone = new HashMap<>(); private final Map<String, String> avDoneHash = new HashMap<>(), avWant = new HashMap<>(); private final Map<String, Object[]> avPart = new HashMap<>();
    private static String hex(byte[] b, int o, int n) { StringBuilder s = new StringBuilder(); for (int i = o; i < o + n; i++) { s.append(Character.forDigit((b[i] >> 4) & 15, 16)).append(Character.forDigit(b[i] & 15, 16)); } return s.toString(); }
    private static byte[] unhex(String s) { byte[] b = new byte[s.length() / 2]; for (int i = 0; i < b.length; i++) b[i] = (byte) ((Character.digit(s.charAt(2 * i), 16) << 4) | Character.digit(s.charAt(2 * i + 1), 16)); return b; }
    private static String hashOf(byte[] b) { java.util.zip.CRC32 c = new java.util.zip.CRC32(); c.update(b, 0, b.length); return Long.toHexString(c.getValue()) + "x" + Integer.toHexString(b.length); }
    /** my own profile picture (a small JPEG, at most about 6 KB), or null for none */
    synchronized void setAvatar(byte[] jpg) { if (jpg == null || jpg.length == 0 || jpg.length > 6000) { myAvatar = null; myAvHash = "0"; } else { myAvatar = jpg; myAvHash = hashOf(jpg); } }
    /** another player's complete profile picture (by player id), or null */
    synchronized byte[] avatarOf(String pid) { return pid == null ? null : avDone.get(pid); }
    synchronized String avatarKey(String pid) { return pid == null ? null : avDoneHash.get(pid); }
    private synchronized List<String> avatarChunks(String hash) {
        List<String> out = new ArrayList<>(); byte[] b = myAvatar; if (b == null || !hash.equals(myAvHash)) return out;
        int total = (b.length + CHUNK - 1) / CHUNK; for (int i = 0; i < total; i++) out.add("AD|" + id + "|" + hash + "|" + i + "|" + total + "|" + hex(b, i * CHUNK, Math.min(CHUNK, b.length - i * CHUNK)));
        return out;
    }
    private void askAvatars() {   // for every player whose picture I do not have yet: ask them directly (repeats until it is complete)
        List<Near> ask = new ArrayList<>(); synchronized (this) { long t = now(); for (Near q : near.values()) if (t - q.seen <= SEEN_TTL && !q.av.equals("0") && !q.av.equals(avDoneHash.get(q.id))) ask.add(q); }
        for (Near q : ask) send("AQ|" + id + "|" + q.av, q.addr, q.port);
    }
    private synchronized void gotChunk(String[] f) {
        try {
            String pid = f[1], h = f[2]; int idx = Integer.parseInt(f[3]), total = Integer.parseInt(f[4]);
            if (!h.equals(avWant.get(pid)) || h.equals(avDoneHash.get(pid)) || total < 1 || total > 16 || idx < 0 || idx >= total) return;
            Object[] part = avPart.get(pid); if (part == null || !h.equals(part[0]) || ((byte[][]) part[1]).length != total) { part = new Object[]{h, new byte[total][]}; avPart.put(pid, part); }
            byte[][] cs = (byte[][]) part[1]; cs[idx] = unhex(f[5]);
            int len = 0; for (byte[] c : cs) { if (c == null) return; len += c.length; }
            byte[] all = new byte[len]; int o = 0; for (byte[] c : cs) { System.arraycopy(c, 0, all, o, c.length); o += c.length; }
            if (hashOf(all).equals(h)) { avDone.put(pid, all); avDoneHash.put(pid, h); avPart.remove(pid); }
        } catch (Throwable t) { }
    }

    private Player byId(String s) { for (Player p : players) if (p != null && p.id.equals(s)) return p; return null; }
    private void copyPose(Player p) { p.hasPose = true; p.x = pose[0]; p.y = pose[1]; p.z = pose[2]; p.heading = pose[3]; p.pitch = pose[4]; p.speed = pose[5]; }
    private static float rd(float v, float k) { return Math.round(v * k) / k; }   // shorter numbers = smaller packets (position 1 cm, angles 0.001 rad, speed 0.1 m/s)
    private static String poseText(Player p) { return (p.hasPose ? 1 : 0) + "," + rd(p.x, 100f) + "," + rd(p.y, 100f) + "," + rd(p.z, 100f) + "," + rd(p.heading, 1000f) + "," + rd(p.pitch, 1000f) + "," + rd(p.speed, 10f); }
    private static void readPose(Player p, String[] v, int o) {
        float[] a = new float[6]; for (int i = 0; i < 6; i++) { a[i] = Float.parseFloat(v[o + 1 + i]); if (Float.isNaN(a[i]) || Float.isInfinite(a[i])) return; }
        p.hasPose = v[o].equals("1"); p.x = a[0]; p.y = a[1]; p.z = a[2]; p.heading = a[3]; p.pitch = a[4]; p.speed = a[5];
    }
    // names may contain emoji (they are 2 UTF-16 chars each): count and cut by code point so an emoji is never split in half
    static int nameLen(String s) { return s == null ? 0 : s.codePointCount(0, s.length()); }
    static String initial(String s) { if (s == null || s.isEmpty()) return "?"; return new String(Character.toChars(s.codePointAt(0))).toUpperCase(); }   // first letter OR the whole first emoji
    private static String clean(String s) { s = s == null ? "" : s.replaceAll("[|,\\n\\r]", " ").trim(); if (s.isEmpty()) s = "Player"; return nameLen(s) > NAME_MAX ? s.substring(0, s.offsetByCodePoints(0, NAME_MAX)) : s; }
    private static long now() { return System.nanoTime() / 1000000L; }
    private void sendLater(final String m, final InetAddress a, final int port) { new Thread(new Runnable() { public void run() { send(m, a, port); } }).start(); }
    volatile int dbgTx, dbgTxErr, dbgRx; volatile String dbgErr = "-", dbgFrom = "-";   // shown in the lobby while we hunt for the "friends not found" problem
    private void send(String m, InetAddress a, int port) { try { byte[] b = (TAG + "|" + m).getBytes(UTF); sock.send(new DatagramPacket(b, b.length, a, port)); dbgTx++; } catch (Throwable t) { dbgTxErr++; dbgErr = String.valueOf(t.getMessage()); } }
    /** every interface's broadcast address: works on a router Wi-Fi and when this or the other phone is the hotspot */
    private void broadcast(String m) {
        for (InetSocketAddress e : extra) send(m, e.getAddress(), e.getPort());
        try { send(m, InetAddress.getByName("255.255.255.255"), PORT);
            for (NetworkInterface ni : Collections.list(NetworkInterface.getNetworkInterfaces())) { if (!ni.isUp() || ni.isLoopback()) continue;
                for (InterfaceAddress ia : ni.getInterfaceAddresses()) {
                    InetAddress bc = ia.getBroadcast();
                    if (bc == null && ia.getAddress() instanceof Inet4Address && ia.getNetworkPrefixLength() > 0 && ia.getNetworkPrefixLength() < 31) {   // Bluetooth (PAN) and some tethering links report no broadcast address: work it out from the address + prefix
                        byte[] ad = ia.getAddress().getAddress(); int mask = -1 << (32 - ia.getNetworkPrefixLength()), ip = ((ad[0] & 255) << 24) | ((ad[1] & 255) << 16) | ((ad[2] & 255) << 8) | (ad[3] & 255), b = ip | ~mask;
                        try { bc = InetAddress.getByAddress(new byte[]{(byte) (b >>> 24), (byte) (b >>> 16), (byte) (b >>> 8), (byte) b}); } catch (Throwable t) { }
                    }
                    if (bc != null) send(m, bc, PORT); } }
        } catch (Throwable t) { }
        try { hintBroadcast(m); } catch (Throwable t) { }
        sweep(m);
    }

    private int sweepAt;
    /** addresses the game read from Android's ConnectivityManager ("a.b.c.d/prefix"): used when NetworkInterface shows nothing (new Android versions hide it) */
    volatile List<String> hints = new ArrayList<>();
    private static byte[] ip4(String s) { try { String[] p = s.split("/")[0].split("\\."); return new byte[]{(byte) Integer.parseInt(p[0]), (byte) Integer.parseInt(p[1]), (byte) Integer.parseInt(p[2]), (byte) Integer.parseInt(p[3])}; } catch (Throwable t) { return null; } }
    private void hintBroadcast(String m) {
        for (String h : hints) { try { byte[] a = ip4(h); int pl = Integer.parseInt(h.split("/")[1]); if (a == null || pl < 8 || pl > 30) continue;
            int mask = -1 << (32 - pl), ip = ((a[0] & 255) << 24) | ((a[1] & 255) << 16) | ((a[2] & 255) << 8) | (a[3] & 255), b = ip | ~mask;
            send(m, InetAddress.getByAddress(new byte[]{(byte) (b >>> 24), (byte) (b >>> 16), (byte) (b >>> 8), (byte) b}), PORT); } catch (Throwable t) { } }
    }
    /** v-new: some routers / phones drop broadcast packets (and the hotspot of some phones never delivers them), but private one-to-one packets still get through.
     *  So besides the broadcast my "H" is also sent straight to the other addresses of my own /24 network (64 per call, the whole sweep takes about 3 s). Mobile-data links are skipped. */
    private void sweep(String m) {
        try {
            List<InetAddress> hosts = new ArrayList<>();
            for (NetworkInterface ni : Collections.list(NetworkInterface.getNetworkInterfaces())) {
                if (!ni.isUp() || ni.isLoopback()) continue;
                String nm = ni.getName() == null ? "" : ni.getName().toLowerCase(Locale.US);
                if (nm.startsWith("rmnet") || nm.startsWith("ccmni") || nm.startsWith("pdp") || nm.startsWith("tun") || nm.startsWith("dummy") || nm.startsWith("v4-") || nm.startsWith("clat")) continue;
                for (InterfaceAddress ia : ni.getInterfaceAddresses()) {
                    if (!(ia.getAddress() instanceof Inet4Address) || ia.getNetworkPrefixLength() < 16 || ia.getNetworkPrefixLength() > 28) continue;
                    byte[] ad = ia.getAddress().getAddress(); if ((ad[0] & 255) == 169) continue;       // 169.254.x.x = no real network
                    int me = ad[3] & 255;
                    for (int h = 1; h < 255; h++) if (h != me) hosts.add(InetAddress.getByAddress(new byte[]{ad[0], ad[1], ad[2], (byte) h}));
                }
            }
            for (String h : hints) { byte[] ad = ip4(h); if (ad == null || (ad[0] & 255) == 169) continue; int me = ad[3] & 255; for (int q = 1; q < 255; q++) if (q != me) hosts.add(InetAddress.getByAddress(new byte[]{ad[0], ad[1], ad[2], (byte) q})); }
            if (hosts.isEmpty()) { String[] subs = {"192.168.43", "192.168.42", "192.168.49", "192.168.1", "192.168.0", "172.20.10"};   // nothing readable: try the usual hotspot / router networks
                for (String sb : subs) { String[] p = sb.split("\\."); for (int q = 1; q < 255; q++) hosts.add(InetAddress.getByAddress(new byte[]{(byte) Integer.parseInt(p[0]), (byte) Integer.parseInt(p[1]), (byte) Integer.parseInt(p[2]), (byte) q})); } }
            if (hosts.isEmpty()) return;
            for (int i = 0; i < 64; i++) send(m, hosts.get((sweepAt + i) % hosts.size()), PORT);
            sweepAt = (sweepAt + 64) % hosts.size();
        } catch (Throwable t) { }
    }
}
