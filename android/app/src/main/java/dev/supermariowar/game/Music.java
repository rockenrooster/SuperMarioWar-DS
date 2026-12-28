package dev.supermariowar.game;

import android.media.AudioAttributes;
import android.media.MediaPlayer;
import android.os.Handler;
import android.os.HandlerThread;

import java.io.FileDescriptor;
import java.io.IOException;

/** One track at a time, straight from the pack; on its own thread, because opening a file takes a while. */
final class Music {
    private final FileDescriptor pack;
    private final Handler thread;
    private MediaPlayer player;
    private boolean paused;

    Music(FileDescriptor pack) {
        this.pack = pack;
        HandlerThread t = new HandlerThread("music");
        t.start();
        thread = new Handler(t.getLooper());
    }
    void play(int serial, long offset, long length, boolean loop, int volume) {
        thread.post(() -> {
            stop();
            paused = false;
            MediaPlayer p = new MediaPlayer();
            try {
                p.setAudioAttributes(new AudioAttributes.Builder().setUsage(AudioAttributes.USAGE_GAME).setContentType(AudioAttributes.CONTENT_TYPE_MUSIC).build());
                p.setDataSource(pack, offset, length);
                p.setLooping(loop);
                p.setVolume(volume / 100f, volume / 100f);
                p.setOnCompletionListener(done -> MainActivity.nativeMusicDone(serial));
                p.prepare();
                p.start();
                player = p;
            } catch (IOException | IllegalStateException e) {
                p.release();
            }
        });
    }
    /** 0 stop, 1 pause, 2 go on, 3 volume */
    void control(int what, int volume) {
        thread.post(() -> {
            if (player == null) return;
            if (what == 0) stop();
            else if (what == 1 && !paused) { player.pause(); paused = true; }
            else if (what == 2 && paused) { player.start(); paused = false; }
            else if (what == 3) player.setVolume(volume / 100f, volume / 100f);
        });
    }
    private void stop() {
        if (player != null) player.release();
        player = null;
    }
}
