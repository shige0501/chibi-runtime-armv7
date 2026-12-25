package chibi.say;

import android.content.Context;
import android.media.AudioFormat;
import android.media.AudioManager;
import android.media.AudioTrack;
import java.io.BufferedReader;
import java.io.DataInputStream;
import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.util.LinkedList;

/**
 * Speaks Japanese text with chibi-say, from Android 1.6 (API 4) on. The program runs as a process of its own, because the static binary does not depend
 * on the C library of an old Android, and because the OS can kill it without taking the app along. It makes the next sentence while one is playing.
 * Android 10 and later do not let an app that targets them run a program from its files folder.
 *
 * All methods return at once and may be called from any thread. The listener is called from the threads of this class.
 */
public class ChibiVoice {
    public interface Listener {
        /** true when the first sound is about to play, false when all was said or stopped */
        void onSpeaking(boolean on);
        void onError(String message);
    }
    public static final int RATE = 24000;
    /** What the folder must hold. An app can carry them in assets and call unpack */
    public static final String[] FILES = {"chibi-say", "chibi-tts-int4.gguf", "chibi-yomi-int4.gguf", "words.tsv"};
    private static final String ENDS = "。！？!?…", OPENING = "「『（(【〈《“‘", CLOSING = "」』）)】〉》\"'”’";
    private static final int AHEAD = 2; // sentences given to the program before they are needed. More of them are wasted by stop()

    private final File dir;
    private final String voice;
    private final float speed;
    private final Listener listener;
    private final LinkedList<String> texts = new LinkedList<String>();   // not yet given to the program
    private final LinkedList<Integer> given = new LinkedList<Integer>(); // given and not finished: the turn of each
    private final LinkedList<byte[]> sound = new LinkedList<byte[]>();   // made and not yet played
    private Process child;
    private int turn;                                                    // stop() raises it; sound of an older turn is dropped
    private boolean closed, playing;
    private float volume = 1;

    /** voice is a name such as "mio"; speed 1 is normal */
    public ChibiVoice(File dir, String voice, float speed, Listener listener) {
        this.dir = dir; this.voice = voice; this.speed = speed; this.listener = listener;
        new Thread("chibi-feed") { public void run() { feed(); } }.start();
        new Thread("chibi-play") { public void run() { play(); } }.start();
    }
    /** Copies FILES from the app's assets, again only when the app file is another one. It takes seconds: call it from a thread */
    public static synchronized void unpack(Context app, File dir) throws IOException {
        long built = new File(app.getApplicationInfo().sourceDir).lastModified() / 1000 * 1000;
        for (String name : FILES) {
            File f = new File(dir, name), part = new File(dir, name + ".part");
            if (f.exists() && f.lastModified() / 1000 * 1000 == built) continue;
            InputStream in = app.getAssets().open(name);
            try {
                FileOutputStream out = new FileOutputStream(part);
                try { byte[] b = new byte[32768]; for (int n; (n = in.read(b)) > 0; ) out.write(b, 0, n); out.getFD().sync(); } finally { out.close(); }
            } finally { in.close(); }
            part.setLastModified(built); // where this fails, the file is copied again next time
            if (f.exists() && !f.delete() || !part.renameTo(f)) throw new IOException("cannot write " + f);
        }
    }

    public synchronized void say(String text) {
        for (String line : text.split("\n")) sentences(line);
        notifyAll();
    }
    /** One sentence a time goes to the program, because it finishes all it was given: this is what stop() has to wait for */
    private void sentences(String line) {
        int from = 0, depth = 0;
        for (int i = 0; i < line.length(); i++) {
            char c = line.charAt(i);
            if (OPENING.indexOf(c) >= 0) depth++;
            else if (CLOSING.indexOf(c) >= 0 && depth > 0) depth--;
            else if (ENDS.indexOf(c) >= 0 && depth == 0) {
                while (i + 1 < line.length() && (ENDS + CLOSING).indexOf(line.charAt(i + 1)) >= 0) i++;
                add(line.substring(from, i + 1)); from = i + 1;
            }
        }
        add(line.substring(from));
    }
    private void add(String s) { if (s.trim().length() > 0) texts.addLast(s); }
    /** The sound stops at once. The program first finishes the one or two sentences it was given, then goes on with new texts */
    public synchronized void stop() { turn++; texts.clear(); sound.clear(); notifyAll(); }
    /** 0 to 1, from the next text on */
    public synchronized void volume(float v) { volume = v; }
    public synchronized boolean speaking() { return playing || !texts.isEmpty() || !given.isEmpty() || !sound.isEmpty(); }
    public synchronized void close() { closed = true; stop(); if (child != null) child.destroy(); }

    private void feed() {
        int fails = 0;
        while (true) {
            Process p;
            synchronized (this) {
                while (!closed && (texts.isEmpty() || given.size() >= AHEAD)) try { wait(); } catch (InterruptedException e) { return; }
                if (closed) return;
                p = child;
            }
            try {
                if (p == null) p = launch();
                String s;
                synchronized (this) {
                    if (texts.isEmpty() || p != child) continue;
                    s = texts.removeFirst();
                    given.addLast(turn);
                }
                p.getOutputStream().write((s + "\n").getBytes("UTF-8"));
                p.getOutputStream().flush();
                fails = 0;
            } catch (IOException e) {
                gone(p);
                synchronized (this) { if (closed) return; }
                listener.onError("cannot run chibi-say: " + e.getMessage());
                if (++fails >= 3) { stop(); fails = 0; } // give up on these texts
                try { Thread.sleep(1000); } catch (InterruptedException x) { return; }
            }
        }
    }

    private Process launch() throws IOException {
        String exe = new File(dir, FILES[0]).getPath();
        try { Runtime.getRuntime().exec(new String[] {"/system/bin/chmod", "700", exe}).waitFor(); } catch (InterruptedException e) { throw new IOException("interrupted"); }
        // On one core the drawing of the screen can halve its speed. The program inherits the priority of the thread that starts it
        android.os.Process.setThreadPriority(android.os.Process.THREAD_PRIORITY_URGENT_DISPLAY);
        final Process p;
        try { p = Runtime.getRuntime().exec(new String[] {exe, dir.getPath(), voice, String.valueOf(speed)}); }
        finally { android.os.Process.setThreadPriority(android.os.Process.THREAD_PRIORITY_DEFAULT); }
        synchronized (this) { child = p; given.clear(); if (closed) p.destroy(); }
        new Thread("chibi-err") { public void run() {
            try {
                BufferedReader r = new BufferedReader(new InputStreamReader(p.getErrorStream(), "UTF-8"), 1024);
                for (String s; (s = r.readLine()) != null; ) if (s.startsWith("ERROR ")) listener.onError(s.substring(6)); else android.util.Log.i("ChibiVoice", s);
            } catch (IOException e) { android.util.Log.d("ChibiVoice", "stderr closed: " + e); }
        } }.start();
        new Thread("chibi-read") { public void run() { read(p); } }.start();
        return p;
    }
    /** The program answers a text with [samples, audio] for each sentence and then a 0 */
    private void read(Process p) {
        try {
            DataInputStream in = new DataInputStream(p.getInputStream());
            while (true) {
                int n = Integer.reverseBytes(in.readInt());
                if (n < 0 || n > RATE * 60) throw new IOException("bad length " + n);
                byte[] b = new byte[n * 2];
                in.readFully(b);
                synchronized (this) {
                    if (child != p) return;
                    while (child == p && !closed && sound.size() >= 4) wait(); // a long sentence comes in parts. The full pipe makes the program wait
                    if (child != p) return;
                    if (n == 0) given.removeFirst(); else if (given.getFirst() == turn) sound.addLast(b);
                    notifyAll();
                }
            }
        } catch (IOException e) {
            boolean lost;
            synchronized (this) { lost = !closed && child == p; }
            if (lost) listener.onError("chibi-say ended: " + e.getMessage());
        } catch (InterruptedException e) { return; }
        gone(p);
    }
    private void gone(Process p) {
        synchronized (this) { if (p == null || child != p) return; child = null; given.clear(); notifyAll(); }
        p.destroy();
    }

    private void play() {
        while (true) {
            int mine; float v;
            synchronized (this) {
                while (!closed && sound.isEmpty()) try { wait(); } catch (InterruptedException e) { return; }
                if (closed) return;
                mine = turn; v = volume; playing = true;
            }
            listener.onSpeaking(true);
            AudioTrack t = null;
            try {
                int min = AudioTrack.getMinBufferSize(RATE, AudioFormat.CHANNEL_CONFIGURATION_MONO, AudioFormat.ENCODING_PCM_16BIT);
                int size = Math.max(min, RATE);
                t = new AudioTrack(AudioManager.STREAM_MUSIC, RATE, AudioFormat.CHANNEL_CONFIGURATION_MONO, AudioFormat.ENCODING_PCM_16BIT, size, AudioTrack.MODE_STREAM);
                if (t.getState() != AudioTrack.STATE_INITIALIZED) throw new IllegalStateException("no AudioTrack");
                t.setStereoVolume(v, v);
                t.play();
                long frames = 0;
                while (true) {
                    byte[] b;
                    synchronized (this) {
                        while (turn == mine && sound.isEmpty() && !(texts.isEmpty() && given.isEmpty())) wait(); // the next sentence is being made
                        if (turn != mine || sound.isEmpty()) break;
                        b = sound.removeFirst();
                    }
                    for (int i = 0; i < b.length && current(mine); ) {
                        int n = t.write(b, i, Math.min(4800, b.length - i));
                        if (n <= 0) throw new IllegalStateException("AudioTrack.write " + n);
                        i += n; frames += n / 2;
                    }
                }
                if (current(mine) && frames * 2 < size) t.write(new byte[size], 0, (int) (size - frames * 2)); // newer Androids start only when the buffer is full
                for (int head = 0, same = 0; current(mine) && same < 20; Thread.sleep(50)) { // until it was heard, or the track stands still for a second
                    int h = t.getPlaybackHeadPosition();
                    if (h >= frames) break;
                    same = h == head ? same + 1 : 0; head = h;
                }
            } catch (InterruptedException e) { return; }
            catch (RuntimeException e) { listener.onError("cannot play: " + e.getMessage()); stop(); }
            finally {
                if (t != null) { try { t.pause(); t.flush(); } catch (IllegalStateException e) { android.util.Log.d("ChibiVoice", "track " + e); } t.release(); }
                synchronized (this) { playing = false; }
                listener.onSpeaking(false);
            }
        }
    }
    private synchronized boolean current(int mine) { return turn == mine; }
}
