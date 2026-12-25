package chibi.say.sample;

import android.app.Activity;
import android.os.Bundle;
import android.util.Log;
import android.view.View;
import android.widget.Button;
import android.widget.EditText;
import android.widget.LinearLayout;
import android.widget.TextView;
import chibi.say.ChibiVoice;
import java.io.IOException;

/** Type, and it speaks. For a test without sound: am start -n chibi.say.sample/.Main --es say テスト --ei percent 0 */
public class Main extends Activity implements ChibiVoice.Listener {
    private volatile ChibiVoice voice;
    private boolean gone;
    private TextView state;

    protected void onCreate(Bundle b) {
        super.onCreate(b);
        LinearLayout all = new LinearLayout(this); all.setOrientation(LinearLayout.VERTICAL);
        final EditText text = new EditText(this); text.setText("こんにちは。文を声にします。");
        Button say = new Button(this), stop = new Button(this);
        say.setText("話す"); stop.setText("止める");
        state = new TextView(this);
        say.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { if (voice != null) { show("作っています"); voice.say(text.getText().toString()); } } });
        stop.setOnClickListener(new View.OnClickListener() { public void onClick(View v) { if (voice != null) voice.stop(); } });
        all.addView(text); all.addView(say); all.addView(stop); all.addView(state);
        setContentView(all);
        show("準備しています");
        new Thread() { public void run() {
            try { ChibiVoice.unpack(Main.this, getFilesDir()); } catch (IOException e) { onError(e.toString()); return; }
            synchronized (Main.this) { if (gone) return; voice = new ChibiVoice(getFilesDir(), "mio", 1, Main.this); }
            show("話せます");
            voice.volume(getIntent().getIntExtra("percent", 100) / 100f);
            String s = getIntent().getStringExtra("say");
            if (s != null) voice.say(s);
        } }.start();
    }
    private void show(final String s) { Log.i("ChibiVoice", s); runOnUiThread(new Runnable() { public void run() { state.setText(s); } }); }
    public void onSpeaking(boolean on) { show(on ? "話しています" : "話せます"); }
    public void onError(String message) { show(message); }
    protected synchronized void onDestroy() { super.onDestroy(); gone = true; if (voice != null) voice.close(); }
}
