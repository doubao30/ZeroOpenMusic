package com.zeroapp.zeroopenmusic;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.ContentResolver;
import android.content.Intent;
import android.content.SharedPreferences;
import android.content.res.Configuration;
import android.database.Cursor;
import android.graphics.Color;
import android.graphics.PorterDuff;
import android.graphics.Typeface;
import android.graphics.drawable.GradientDrawable;
import android.net.Uri;
import android.os.Bundle;
import android.os.Environment;
import android.os.Handler;
import android.os.Looper;
import android.provider.DocumentsContract;
import android.text.InputType;
import android.text.TextUtils;
import android.util.TypedValue;
import android.view.Gravity;
import android.view.MotionEvent;
import android.view.View;
import android.view.ViewGroup;
import android.view.animation.LayoutAnimationController;
import android.view.animation.OvershootInterpolator;
import android.widget.ArrayAdapter;
import android.widget.Button;
import android.widget.CheckBox;
import android.widget.EditText;
import android.widget.FrameLayout;
import android.widget.LinearLayout;
import android.widget.ListView;
import android.widget.ProgressBar;
import android.widget.RadioButton;
import android.widget.RadioGroup;
import android.widget.ScrollView;
import android.widget.TextView;
import android.widget.Toast;

import java.io.File;
import java.io.FileOutputStream;
import java.io.IOException;
import java.io.InputStream;
import java.io.OutputStream;
import java.util.ArrayList;
import java.util.HashSet;
import java.util.List;
import java.util.Locale;
import java.util.Set;
import java.util.concurrent.atomic.AtomicBoolean;

/** Zero Open Music Android 主界面：横竖屏自适应、适度动画、离线解密转换。 */
public class MainActivity extends Activity {
    private static final int REQ_FILES = 1001;
    private static final int REQ_INPUT_TREE = 1002;
    private static final int REQ_OUTPUT_TREE = 1003;
    private static final String HINT = "提示：如果 QQ 音乐转换失败，可能是因为下载的音质是臻品全景声或臻品母带，改为 SQ 无损或 Hi-Res 无损等普通音质就可以解决；其他音乐平台也一样。";

    private static final class InputFile {
        final Uri uri;
        final String name;
        final long size;
        InputFile(Uri uri, String name, long size) { this.uri = uri; this.name = name; this.size = size; }
    }

    private final List<InputFile> files = new ArrayList<>();
    private final Handler ui = new Handler(Looper.getMainLooper());
    private final StringBuilder logBuilder = new StringBuilder();
    private final AtomicBoolean cancelRequested = new AtomicBoolean(false);

    private SharedPreferences prefs;
    private int nameFormat = 2;
    private int decryptMode = 0;
    private boolean skipExisting = true;
    private Uri outputTreeUri = null;
    private File defaultOutputDir;
    private volatile boolean running = false;

    private boolean dark;
    private int cBg, cFg, cFgDim, cBorder, cFieldBg, cSubtle, cAccent, cAccentText, cError, cButton;

    // 顶栏
    private LinearLayout rootContent;
    private LinearLayout headerRow;
    private android.widget.ImageView logoImage;
    private TextView titleText, versionText;
    private Button settingsButton;
    // 文件区
    private LinearLayout actionRow;
    private Button selectFilesButton, selectFolderButton, clearButton;
    private TextView fileCountText, hintText;
    private FrameLayout fileBox;
    private ListView fileList;
    private TextView emptyText;
    private ArrayAdapter<String> adapter;
    // 输出区
    private LinearLayout outputRow, startRow, logBox;
    private TextView outputLabel, outputPathText, progressText, statusText, logHintText, logText;
    private Button outputChooseButton, outputOpenButton, startButton, stopButton;
    private ProgressBar progressBar;
    private ScrollView logScroll;
    private UpdateChecker updateChecker;
    private android.animation.ObjectAnimator progressAnim;

    @Override
    protected void onCreate(Bundle savedInstanceState) {
        super.onCreate(savedInstanceState);
        prefs = getSharedPreferences("zero_open_music", MODE_PRIVATE);
        nameFormat = prefs.getInt("name_format", 2);
        decryptMode = prefs.getInt("decrypt_mode", 0);
        skipExisting = prefs.getBoolean("skip_existing", true);
        String savedTree = prefs.getString("output_tree", "");
        if (!savedTree.isEmpty()) outputTreeUri = Uri.parse(savedTree);
        File music = getExternalFilesDir(Environment.DIRECTORY_MUSIC);
        if (music == null) music = new File(getFilesDir(), "Music");
        defaultOutputDir = new File(music, "Zero Open Music");
        if (!defaultOutputDir.exists()) defaultOutputDir.mkdirs();

        buildContentView();
        updateChecker = new UpdateChecker(this);
        appendLog("Zero Open Music v" + BuildConfig.VERSION_NAME);
        appendLog("[*] 功能：把各音乐软件的加密音频转换为通用格式");
        appendLog("[*] 支持：酷狗 .kgm / .kgma / .vpr；网易云 .ncm；酷我 .kwm；喜马拉雅/虾米 .xm；QQ 音乐 .mflac / .mflac0 / .mgg / .mgg1（需 Windows 版组件）");
        appendLog("[*] 选择文件 → 选择输出目录 → 开始转换");
        animateEntrance();
        ui.postDelayed(() -> { if (updateChecker != null) updateChecker.checkAtStartup(); }, 1200);
    }

    private void buildContentView() {
        setContentView(R.layout.activity_main);
        dark = (getResources().getConfiguration().uiMode & Configuration.UI_MODE_NIGHT_MASK) == Configuration.UI_MODE_NIGHT_YES;
        if (dark) {
            cBg = Color.parseColor("#121212"); cFg = Color.parseColor("#F0F0F0"); cFgDim = Color.parseColor("#9C9C9C");
            cBorder = Color.parseColor("#3C3C3C"); cFieldBg = Color.parseColor("#1A1A1A"); cSubtle = Color.parseColor("#181818");
            cAccent = Color.parseColor("#E8E8E8"); cAccentText = Color.parseColor("#111111"); cError = Color.parseColor("#FF6B6B");
            cButton = Color.parseColor("#242424");
        } else {
            cBg = Color.WHITE; cFg = Color.parseColor("#111111"); cFgDim = Color.parseColor("#666666");
            cBorder = Color.parseColor("#D4D4D4"); cFieldBg = Color.parseColor("#FAFAFA"); cSubtle = Color.parseColor("#F6F6F6");
            cAccent = Color.parseColor("#111111"); cAccentText = Color.WHITE; cError = Color.parseColor("#C62828");
            cButton = Color.parseColor("#F0F0F0");
        }
        getWindow().setStatusBarColor(cBg);
        getWindow().setNavigationBarColor(cBg);
        getWindow().getDecorView().setSystemUiVisibility(dark ? 0 : View.SYSTEM_UI_FLAG_LIGHT_STATUS_BAR);

        rootContent = findViewById(R.id.root_content);
        headerRow = findViewById(R.id.header_row);
        logoImage = findViewById(R.id.logo_image);
        titleText = findViewById(R.id.title_text);
        versionText = findViewById(R.id.version_text);
        settingsButton = findViewById(R.id.settings_button);
        actionRow = findViewById(R.id.action_row);
        selectFilesButton = findViewById(R.id.select_files_button);
        selectFolderButton = findViewById(R.id.select_folder_button);
        clearButton = findViewById(R.id.clear_button);
        fileCountText = findViewById(R.id.file_count_text);
        hintText = findViewById(R.id.hint_text);
        fileBox = findViewById(R.id.file_box);
        fileList = findViewById(R.id.file_list);
        emptyText = findViewById(R.id.empty_text);
        outputLabel = findViewById(R.id.output_label);
        outputRow = findViewById(R.id.output_row);
        outputPathText = findViewById(R.id.output_path_text);
        outputChooseButton = findViewById(R.id.output_choose_button);
        outputOpenButton = findViewById(R.id.output_open_button);
        startRow = findViewById(R.id.start_row);
        startButton = findViewById(R.id.start_button);
        stopButton = findViewById(R.id.stop_button);
        progressBar = findViewById(R.id.progress_bar);
        progressText = findViewById(R.id.progress_text);
        statusText = findViewById(R.id.status_text);
        logBox = findViewById(R.id.log_box);
        logHintText = findViewById(R.id.log_hint_text);
        logText = findViewById(R.id.log_text);
        logScroll = findViewById(R.id.log_scroll);

        rootContent.setBackgroundColor(cBg);
        titleText.setText("Zero Open Music");
        versionText.setText("v" + BuildConfig.VERSION_NAME);
        styleText(titleText, cFg, 20, Typeface.BOLD);
        styleText(versionText, cFgDim, 12, Typeface.NORMAL);
        styleText(fileCountText, cFgDim, 12, Typeface.NORMAL);
        styleText(hintText, cFg, 12, Typeface.BOLD);
        hintText.setText(HINT);
        styleText(emptyText, cFgDim, 13, Typeface.NORMAL);
        styleText(outputLabel, cFgDim, 13, Typeface.NORMAL);
        styleText(outputPathText, cFg, 12, Typeface.NORMAL);
        outputPathText.setBackground(roundRect(cFieldBg, cBorder, 6));
        outputPathText.setPadding(dp(8), dp(8), dp(8), dp(8));
        styleText(progressText, cFgDim, 12, Typeface.NORMAL);
        styleText(statusText, cFg, 13, Typeface.NORMAL);
        styleText(logHintText, cFg, 11, Typeface.BOLD);
        logHintText.setText(HINT);
        logHintText.setBackground(roundRect(cBg, null, 4));
        logHintText.setPadding(dp(8), dp(6), dp(8), dp(6));
        styleMono(logText, cFgDim, 11);
        logText.setText(logBuilder.toString());
        logText.setBackgroundColor(Color.TRANSPARENT);
        logText.setPadding(dp(8), dp(8), dp(8), dp(8));

        // 卡片和边框
        View hintBox = findViewById(R.id.hint_box);
        hintBox.setBackground(roundRect(cSubtle, cBorder, 6));
        hintBox.setPadding(dp(8), dp(6), dp(8), dp(6));
        fileBox.setBackground(roundRect(cFieldBg, cBorder, 6));
        logBox.setBackground(roundRect(cSubtle, cBorder, 6));
        View logDivider = findViewById(R.id.log_divider);
        logDivider.setBackgroundColor(cBorder);
        outputLabel.setTextColor(cFgDim);

        // 按钮
        styleButton(settingsButton, false);
        styleButton(selectFilesButton, true);
        styleButton(selectFolderButton, false);
        styleButton(clearButton, false);
        styleButton(outputChooseButton, false);
        styleButton(outputOpenButton, false);
        styleButton(startButton, true);
        styleButton(stopButton, false);

        // 列表
        adapter = new ArrayAdapter<String>(this, android.R.layout.simple_list_item_1, new ArrayList<>()) {
            @Override
            public View getView(int position, View convertView, ViewGroup parent) {
                TextView tv = (TextView) super.getView(position, convertView, parent);
                tv.setTextColor(cFg);
                tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13);
                tv.setSingleLine(true);
                tv.setEllipsize(TextUtils.TruncateAt.MIDDLE);
                tv.setPadding(dp(8), dp(6), dp(8), dp(6));
                return tv;
            }
        };
        fileList.setAdapter(adapter);
        fileList.setDivider(null);
        fileList.setSelector(android.R.color.transparent);
        fileList.setBackgroundColor(Color.TRANSPARENT);
        fileList.setLayoutAnimation(new LayoutAnimationController(android.view.animation.AnimationUtils.loadAnimation(this, R.anim.item_fade), 0.08f));
        fileList.setOnItemLongClickListener((parent, view, position, id) -> {
            if (running || position < 0 || position >= files.size()) return true;
            new AlertDialog.Builder(this)
                    .setTitle("移除文件")
                    .setMessage("要从列表中移除「" + files.get(position).name + "」吗？")
                    .setNegativeButton("取消", null)
                    .setPositiveButton("移除", (d, w) -> { files.remove(position); refreshFiles(); })
                    .show();
            return true;
        });

        progressBar.setMax(1000);
        progressBar.setProgressTintList(android.content.res.ColorStateList.valueOf(cAccent));
        progressBar.setProgressBackgroundTintList(android.content.res.ColorStateList.valueOf(cBorder));

        setupListeners();
        refreshFiles();
        refreshOutputPath();
        updateUiState();
    }

    private void setupListeners() {
        settingsButton.setOnClickListener(v -> showSettingsDialog());
        selectFilesButton.setOnClickListener(v -> pickFiles());
        selectFolderButton.setOnClickListener(v -> pickInputTree());
        clearButton.setOnClickListener(v -> { if (!running) { files.clear(); refreshFiles(); appendLog("已清空文件列表"); } });
        outputChooseButton.setOnClickListener(v -> pickOutputTree());
        outputOpenButton.setOnClickListener(v -> showOutputInfo());
        startButton.setOnClickListener(v -> startConversion());
        stopButton.setOnClickListener(v -> {
            if (running) {
                cancelRequested.set(true);
                statusText.setText("正在停止…");
                appendLog("已请求停止转换");
            }
        });
        for (Button b : new Button[]{selectFilesButton, selectFolderButton, clearButton, outputChooseButton, outputOpenButton, startButton, stopButton, settingsButton}) {
            b.setOnTouchListener((v, event) -> {
                if (event.getAction() == MotionEvent.ACTION_DOWN) v.animate().scaleX(0.96f).scaleY(0.96f).setDuration(80).start();
                else if (event.getAction() == MotionEvent.ACTION_UP || event.getAction() == MotionEvent.ACTION_CANCEL)
                    v.animate().scaleX(1f).scaleY(1f).setDuration(120).start();
                return false;
            });
        }
    }

    private void styleText(TextView tv, int color, float sp, int style) {
        tv.setTextColor(color);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, sp);
        tv.setTypeface(Typeface.create(tv.getTypeface(), style));
    }

    private void styleMono(TextView tv, int color, float sp) {
        tv.setTextColor(color);
        tv.setTextSize(TypedValue.COMPLEX_UNIT_SP, sp);
        tv.setTypeface(Typeface.MONOSPACE);
    }

    private GradientDrawable roundRect(int fill, Integer stroke, float radiusDp) {
        GradientDrawable g = new GradientDrawable();
        g.setColor(fill);
        g.setCornerRadius(TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, radiusDp, getResources().getDisplayMetrics()));
        if (stroke != null) g.setStroke(dp(1), stroke);
        return g;
    }

    private void styleButton(Button b, boolean primary) {
        b.setAllCaps(false);
        b.setTextColor(primary ? cAccentText : cFg);
        b.setTextSize(TypedValue.COMPLEX_UNIT_SP, 13);
        b.setTypeface(Typeface.create(b.getTypeface(), primary ? Typeface.BOLD : Typeface.NORMAL));
        b.setMinHeight(dp(42));
        b.setMinimumHeight(dp(42));
        b.setPadding(dp(12), dp(6), dp(12), dp(6));
        b.setBackground(roundRect(primary ? cAccent : cButton, primary ? cAccent : cBorder, 6));
        b.setElevation(0f);
        b.setStateListAnimator(null);
    }

    private void styleSmallButton(Button b, boolean primary) {
        b.setAllCaps(false);
        b.setTextColor(primary ? cAccentText : cFg);
        b.setTextSize(TypedValue.COMPLEX_UNIT_SP, 12);
        b.setMinHeight(dp(36));
        b.setMinimumHeight(dp(36));
        b.setPadding(dp(10), dp(4), dp(10), dp(4));
        b.setBackground(roundRect(primary ? cAccent : cButton, primary ? cAccent : cBorder, 5));
        b.setElevation(0f);
        b.setStateListAnimator(null);
    }

    private int dp(int v) { return (int) TypedValue.applyDimension(TypedValue.COMPLEX_UNIT_DIP, v, getResources().getDisplayMetrics()); }

    private void animateEntrance() {
        headerRow.setAlpha(0f); headerRow.setTranslationY(-dp(18));
        actionRow.setAlpha(0f); actionRow.setTranslationY(dp(14));
        fileBox.setAlpha(0f); fileBox.setScaleX(0.97f); fileBox.setScaleY(0.97f);
        outputRow.setAlpha(0f); outputRow.setTranslationY(dp(12));
        startRow.setAlpha(0f); startRow.setTranslationY(dp(12));
        logBox.setAlpha(0f); logBox.setTranslationY(dp(16));
        logoImage.setRotation(-14f);
        logoImage.animate().rotation(0f).alpha(1f).setDuration(480).setInterpolator(new OvershootInterpolator(1.4f)).start();
        headerRow.animate().alpha(1f).translationY(0f).setDuration(320).start();
        actionRow.animate().alpha(1f).translationY(0f).setStartDelay(70).setDuration(320).start();
        fileBox.animate().alpha(1f).scaleX(1f).scaleY(1f).setStartDelay(130).setDuration(360).start();
        outputRow.animate().alpha(1f).translationY(0f).setStartDelay(190).setDuration(320).start();
        startRow.animate().alpha(1f).translationY(0f).setStartDelay(240).setDuration(320).start();
        logBox.animate().alpha(1f).translationY(0f).setStartDelay(290).setDuration(360).start();
    }

    @Override
    public void onConfigurationChanged(Configuration newConfig) {
        super.onConfigurationChanged(newConfig);
        // 横竖屏切换：重新加载对应布局，保留文件列表/设置/转换任务，重播过渡动画
        buildContentView();
        animateEntrance();
    }

    // ------------------------------- 文件选择
    private void pickFiles() {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT);
        intent.addCategory(Intent.CATEGORY_OPENABLE);
        intent.setType("*/*");
        intent.putExtra(Intent.EXTRA_ALLOW_MULTIPLE, true);
        try {
            startActivityForResult(intent, REQ_FILES);
        } catch (Exception e) {
            toast("无法打开系统文件选择器");
        }
    }

    private void pickInputTree() {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
        intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION);
        try {
            startActivityForResult(intent, REQ_INPUT_TREE);
        } catch (Exception e) {
            toast("无法打开文件夹选择器");
        }
    }

    private void pickOutputTree() {
        Intent intent = new Intent(Intent.ACTION_OPEN_DOCUMENT_TREE);
        intent.addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_WRITE_URI_PERMISSION | Intent.FLAG_GRANT_PERSISTABLE_URI_PERMISSION);
        try {
            startActivityForResult(intent, REQ_OUTPUT_TREE);
        } catch (Exception e) {
            toast("无法打开文件夹选择器");
        }
    }

    @Override
    protected void onActivityResult(int requestCode, int resultCode, Intent data) {
        super.onActivityResult(requestCode, resultCode, data);
        if (resultCode != RESULT_OK || data == null) return;
        if (requestCode == REQ_FILES) {
            int added = 0;
            if (data.getClipData() != null) {
                for (int i = 0; i < data.getClipData().getItemCount(); i++) {
                    Uri uri = data.getClipData().getItemAt(i).getUri();
                    if (addInputUri(uri)) added++;
                }
            } else if (data.getData() != null) {
                if (addInputUri(data.getData())) added++;
            }
            if (added > 0) { refreshFiles(); appendLog("已选择 " + added + " 个文件"); }
            else toast("没有添加新文件（可能不是受支持的加密格式或已在列表中）");
        } else if (requestCode == REQ_INPUT_TREE) {
            final Uri treeUri = data.getData();
            if (treeUri == null) return;
            try {
                getContentResolver().takePersistableUriPermission(treeUri, Intent.FLAG_GRANT_READ_URI_PERMISSION);
            } catch (Exception ignored) {}
            statusText.setText("正在扫描文件夹…");
            new Thread(() -> {
                List<InputFile> found = new ArrayList<>();
                scanTree(treeUri, 0, found);
                ui.post(() -> {
                    int added = 0;
                    for (InputFile f : found) if (addInputFile(f)) added++;
                    refreshFiles();
                    statusText.setText("就绪");
                    appendLog("从文件夹添加 " + added + " 个受支持的加密音频");
                    if (added == 0) toast("该文件夹里没有受支持的加密音频");
                });
            }, "zero-folder-scan").start();
        } else if (requestCode == REQ_OUTPUT_TREE) {
            Uri uri = data.getData();
            if (uri == null) return;
            try {
                getContentResolver().takePersistableUriPermission(uri, Intent.FLAG_GRANT_READ_URI_PERMISSION | Intent.FLAG_GRANT_WRITE_URI_PERMISSION);
            } catch (Exception ignored) {}
            outputTreeUri = uri;
            prefs.edit().putString("output_tree", uri.toString()).apply();
            refreshOutputPath();
            appendLog("输出目录已切换为自定义文件夹");
        }
    }

    private boolean addInputUri(Uri uri) {
        if (uri == null) return false;
        String name = queryDisplayName(uri, null);
        long size = querySize(uri);
        return addInputFile(new InputFile(uri, name, size));
    }

    private boolean addInputFile(InputFile f) {
        if (f == null || f.name == null || f.name.isEmpty()) return false;
        if (!Decryptor.isSupportedName(f.name)) return false;
        for (InputFile e : files) if (e.name.equals(f.name) && e.size == f.size) return false;
        files.add(f);
        return true;
    }

    private String queryDisplayName(Uri uri, String fallback) {
        try (Cursor c = getContentResolver().query(uri, new String[]{DocumentsContract.Document.COLUMN_DISPLAY_NAME}, null, null, null)) {
            if (c != null && c.moveToFirst()) {
                String n = c.getString(0);
                if (n != null && !n.isEmpty()) return n;
            }
        } catch (Exception ignored) {}
        String last = uri.getLastPathSegment();
        if (last != null) {
            int slash = last.lastIndexOf('/');
            return slash >= 0 ? last.substring(slash + 1) : last;
        }
        return fallback == null ? "未知文件" : fallback;
    }

    private long querySize(Uri uri) {
        try (Cursor c = getContentResolver().query(uri, new String[]{DocumentsContract.Document.COLUMN_SIZE}, null, null, null)) {
            if (c != null && c.moveToFirst()) return c.getLong(0);
        } catch (Exception ignored) {}
        return 0;
    }

    private void scanTree(Uri treeUri, int depth, List<InputFile> out) {
        if (depth > 12) return;
        String rootId = DocumentsContract.getTreeDocumentId(treeUri);
        Uri children = DocumentsContract.buildChildDocumentsUriUsingTree(treeUri, rootId);
        String[] cols = {DocumentsContract.Document.COLUMN_DOCUMENT_ID, DocumentsContract.Document.COLUMN_DISPLAY_NAME,
                DocumentsContract.Document.COLUMN_MIME_TYPE, DocumentsContract.Document.COLUMN_SIZE};
        try (Cursor c = getContentResolver().query(children, cols, null, null, null)) {
            if (c == null) return;
            while (c.moveToNext()) {
                String docId = c.getString(0);
                String name = c.getString(1);
                String mime = c.getString(2);
                long size = c.isNull(3) ? 0 : c.getLong(3);
                if (DocumentsContract.Document.MIME_TYPE_DIR.equals(mime)) {
                    Uri childUri = DocumentsContract.buildTreeDocumentUri(treeUri.getAuthority(), docId);
                    scanTree(childUri, depth + 1, out);
                } else if (Decryptor.isSupportedName(name)) {
                    Uri docUri = DocumentsContract.buildDocumentUriUsingTree(treeUri, docId);
                    out.add(new InputFile(docUri, name, size));
                }
            }
        } catch (Exception ignored) {}
    }

    private void refreshFiles() {
        List<String> names = new ArrayList<>();
        for (InputFile f : files) names.add(f.name + (f.size > 0 ? "    " + humanSize(f.size) : ""));
        adapter.clear();
        adapter.addAll(names);
        adapter.notifyDataSetChanged();
        fileList.scheduleLayoutAnimation();
        fileCountText.setText("已选 " + files.size() + " 个文件");
        emptyText.setVisibility(files.isEmpty() ? View.VISIBLE : View.GONE);
        updateUiState();
    }

    private String humanSize(long bytes) {
        if (bytes < 1024) return bytes + " B";
        if (bytes < 1024 * 1024) return String.format(Locale.ROOT, "%.1f KB", bytes / 1024.0);
        return String.format(Locale.ROOT, "%.1f MB", bytes / 1024.0 / 1024.0);
    }

    private void refreshOutputPath() {
        if (outputTreeUri == null) {
            outputPathText.setText(defaultOutputDir.getAbsolutePath());
        } else {
            String name = queryDisplayName(DocumentsContract.buildDocumentUriUsingTree(outputTreeUri, DocumentsContract.getTreeDocumentId(outputTreeUri)), "自定义文件夹");
            outputPathText.setText("自定义文件夹：" + name);
        }
    }

    private void showOutputInfo() {
        StringBuilder sb = new StringBuilder();
        sb.append("默认输出目录：\n").append(defaultOutputDir.getAbsolutePath()).append("\n\n");
        if (outputTreeUri != null) sb.append("当前使用：自定义文件夹（").append(outputPathText.getText()).append("）\n\n");
        File[] list = defaultOutputDir.listFiles();
        int count = 0;
        if (list != null) {
            for (File f : list) {
                if (f.isFile()) {
                    if (count < 20) sb.append("• ").append(f.getName()).append("\n");
                    count++;
                }
            }
        }
        if (count == 0) sb.append("还没有输出文件");
        else if (count > 20) sb.append("… 共 ").append(count).append(" 个文件");
        new AlertDialog.Builder(this).setTitle("输出目录").setMessage(sb.toString()).setPositiveButton("知道了", null).show();
    }

    private void updateUiState() {
        startButton.setEnabled(!running && !files.isEmpty());
        startButton.setAlpha(startButton.isEnabled() ? 1f : 0.45f);
        startButton.setText(running ? "转换中…" : "开始转换");
        stopButton.setEnabled(running);
        stopButton.setAlpha(running ? 1f : 0.45f);
        selectFilesButton.setEnabled(!running); selectFolderButton.setEnabled(!running);
        clearButton.setEnabled(!running && !files.isEmpty());
        clearButton.setAlpha(clearButton.isEnabled() ? 1f : 0.45f);
        selectFilesButton.setAlpha(running ? 0.45f : 1f);
        selectFolderButton.setAlpha(running ? 0.45f : 1f);
        outputChooseButton.setEnabled(!running); outputChooseButton.setAlpha(running ? 0.45f : 1f);
    }

    // ------------------------------- 输出目标
    private File uniqueFile(File dir, String name) {
        File f = new File(dir, name);
        if (!f.exists()) return f;
        int dot = name.lastIndexOf('.');
        String stem = dot > 0 ? name.substring(0, dot) : name;
        String ext = dot > 0 ? name.substring(dot) : "";
        for (int i = 2; i < 10000; i++) {
            f = new File(dir, stem + " (" + i + ")" + ext);
            if (!f.exists()) return f;
        }
        return new File(dir, System.currentTimeMillis() + "_" + name);
    }
    private boolean outputExists(String name) {
        if (outputTreeUri == null) return new File(defaultOutputDir, name).exists();
        return treeChildNames().contains(name);
    }
    private Set<String> treeChildNames() {
        Set<String> set = new HashSet<>();
        if (outputTreeUri == null) return set;
        try {
            String rootId = DocumentsContract.getTreeDocumentId(outputTreeUri);
            Uri children = DocumentsContract.buildChildDocumentsUriUsingTree(outputTreeUri, rootId);
            try (Cursor c = getContentResolver().query(children, new String[]{DocumentsContract.Document.COLUMN_DISPLAY_NAME}, null, null, null)) {
                if (c != null) while (c.moveToNext()) { String n = c.getString(0); if (n != null) set.add(n); }
            }
        } catch (Exception ignored) {}
        return set;
    }
    private String uniqueTreeName(String name) {
        Set<String> existing = treeChildNames();
        if (!existing.contains(name)) return name;
        int dot = name.lastIndexOf('.');
        String stem = dot > 0 ? name.substring(0, dot) : name;
        String ext = dot > 0 ? name.substring(dot) : "";
        for (int i = 2; i < 10000; i++) {
            String cand = stem + " (" + i + ")" + ext;
            if (!existing.contains(cand)) return cand;
        }
        return System.currentTimeMillis() + "_" + name;
    }
    private static String mimeForExt(String name) {
        String l = name.toLowerCase(Locale.ROOT);
        if (l.endsWith(".flac")) return "audio/flac";
        if (l.endsWith(".mp3")) return "audio/mpeg";
        if (l.endsWith(".ogg")) return "audio/ogg";
        if (l.endsWith(".m4a")) return "audio/mp4";
        if (l.endsWith(".wav")) return "audio/wav";
        if (l.endsWith(".aac")) return "audio/aac";
        return "application/octet-stream";
    }
    private OutputStream openOutput(String targetName) throws IOException {
        if (outputTreeUri == null) {
            if (!defaultOutputDir.exists()) defaultOutputDir.mkdirs();
            File out = new File(defaultOutputDir, targetName);
            return new FileOutputStream(out);
        }
        ContentResolver resolver = getContentResolver();
        String rootId = DocumentsContract.getTreeDocumentId(outputTreeUri);
        Uri parent = DocumentsContract.buildDocumentUriUsingTree(outputTreeUri, rootId);
        Uri doc = DocumentsContract.createDocument(resolver, parent, mimeForExt(targetName), targetName);
        if (doc == null) throw new IOException("无法在所选文件夹创建输出文件");
        OutputStream os = resolver.openOutputStream(doc, "w");
        if (os == null) throw new IOException("无法写入输出文件");
        return os;
    }

    // ------------------------------- 转换
    private void startConversion() {
        if (running || files.isEmpty()) return;
        final List<InputFile> snapshot = new ArrayList<>(files);
        final int fmt = nameFormat;
        final boolean skip = skipExisting;
        final int total = snapshot.size();
        running = true; cancelRequested.set(false);
        updateUiState();
        progressBar.setProgress(0);
        progressText.setText("0/" + total);
        statusText.setText("准备转换…");
        appendLog("开始转换，共 " + total + " 个文件");
        new Thread(() -> {
            int decrypted = 0, skipped = 0, failed = 0;
            for (int i = 0; i < snapshot.size(); i++) {
                if (cancelRequested.get()) break;
                InputFile item = snapshot.get(i);
                final int index = i;
                ui.post(() -> {
                    statusText.setText("正在转换：" + item.name + "（" + (index + 1) + "/" + total + "）");
                    progressText.setText((index + 1) + "/" + total);
                });
                File temp = null;
                OutputStream os = null;
                try {
                    Decryptor.Kind kind = Decryptor.kindForName(item.name);
                    if (kind == Decryptor.Kind.UNSUPPORTED) throw new IOException("不支持的加密格式");
                    if (kind == Decryptor.Kind.QQ) throw new IOException("安卓版暂不支持 QQ 音乐加密格式（需要 Windows 版 QQ 音乐组件），请使用 Windows 版转换");
                    temp = File.createTempFile("zero_src_", ".tmp", getCacheDir());
                    copyUri(item.uri, temp);
                    String ext = Decryptor.extensionFor(temp, kind);
                    if (ext.isEmpty()) ext = ".mp3";
                    String targetName = FileNaming.targetFileName(temp, item.name, kind, fmt);
                    if (targetName.isEmpty()) targetName = FileNaming.completeBaseName(item.name) + ext;
                    if (skip && outputExists(targetName)) {
                        skipped++;
                        final String msg = "[*] 跳过已存在：" + targetName;
                        ui.post(() -> appendLog(msg));
                        continue;
                    }
                    if (outputTreeUri == null) {
                        targetName = uniqueFile(defaultOutputDir, targetName).getName();
                    } else {
                        targetName = uniqueTreeName(targetName);
                    }
                    final String finalName = targetName;
                    os = openOutput(targetName);
                    final int baseDone = i;
                    final String finalExt = ext;
                    Decryptor.decrypt(temp, kind, os, cancelRequested::get, fraction -> ui.post(() -> {
                        int pct = (int) Math.round(((baseDone + fraction) / total) * 1000.0);
                        smoothProgress(pct);
                    }));
                    os.close(); os = null;
                    decrypted++;
                    ui.post(() -> appendLog("[√] 成功：" + item.name + " → " + finalName + "（" + finalExt + "）"));
                } catch (Exception e) {
                    if (os != null) try { os.close(); } catch (Exception ignored) {}
                    if (cancelRequested.get()) {
                        ui.post(() -> appendLog("[*] 已停止：" + item.name));
                        break;
                    }
                    failed++;
                    final String reason = e.getMessage() == null ? e.getClass().getSimpleName() : e.getMessage();
                    ui.post(() -> appendLog("[×] 失败：" + item.name + "：" + reason));
                } finally {
                    if (os != null) try { os.close(); } catch (Exception ignored) {}
                    if (temp != null) //noinspection ResultOfMethodCallIgnored
                        temp.delete();
                }
                final int done = i + 1;
                final int decNow = decrypted, skipNow = skipped, failNow = failed;
                ui.post(() -> {
                    progressBar.setProgress((int) Math.round(done * 1000.0 / total));
                    progressText.setText(done + "/" + total);
                });
            }
            final int dec = decrypted, skipCount = skipped, failCount = failed;
            final boolean cancelled = cancelRequested.get();
            ui.post(() -> {
                running = false;
                updateUiState();
                String summary = (cancelled ? "已停止：" : "转换完成：") + "成功 " + dec + " 个，跳过 " + skipCount + " 个，失败 " + failCount + " 个";
                statusText.setText(summary);
                statusText.setTextColor(failCount > 0 || cancelled ? cError : cFg);
                appendLog(summary);
                if (!cancelled && failCount == 0) toast("转换完成！");
            });
        }, "zero-convert").start();
    }

    private void smoothProgress(int target) {
        if (progressAnim != null) progressAnim.cancel();
        progressAnim = android.animation.ObjectAnimator.ofInt(progressBar, "progress", progressBar.getProgress(), target);
        progressAnim.setDuration(260);
        progressAnim.start();
    }

    private void copyUri(Uri uri, File dest) throws IOException {
        try (InputStream in = getContentResolver().openInputStream(uri)) {
            if (in == null) throw new IOException("无法读取源文件");
            try (FileOutputStream out = new FileOutputStream(dest)) {
                byte[] buf = new byte[64 * 1024];
                int n;
                while ((n = in.read(buf)) > 0) out.write(buf, 0, n);
            }
        }
    }

    // ------------------------------- 日志/状态
    private void appendLog(String line) {
        logBuilder.append(line).append('\n');
        if (logText != null) {
            logText.setText(logBuilder.toString());
            logScroll.post(() -> logScroll.fullScroll(View.FOCUS_DOWN));
        }
    }
    private void toast(String s) { Toast.makeText(this, s, Toast.LENGTH_SHORT).show(); }

    // ------------------------------- 设置/帮助
    private void showSettingsDialog() {
        final AlertDialog dialog = new AlertDialog.Builder(this).create();
        LinearLayout wrapper = new LinearLayout(this);
        wrapper.setOrientation(LinearLayout.VERTICAL);
        wrapper.setPadding(dp(18), dp(8), dp(18), dp(8));
        wrapper.setBackgroundColor(cBg);

        LinearLayout tabs = new LinearLayout(this);
        tabs.setOrientation(LinearLayout.HORIZONTAL);
        Button tabSettings = new Button(this);
        Button tabHelp = new Button(this);
        styleSmallButton(tabSettings, true); tabSettings.setText("设置");
        styleSmallButton(tabHelp, false); tabHelp.setText("帮助");
        LinearLayout.LayoutParams tabLp = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
        tabs.addView(tabSettings, tabLp);
        LinearLayout.LayoutParams tabLp2 = new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f);
        tabLp2.setMargins(dp(8), 0, 0, 0);
        tabs.addView(tabHelp, tabLp2);
        wrapper.addView(tabs);

        ScrollView scroll = new ScrollView(this);
        LinearLayout body = new LinearLayout(this);
        body.setOrientation(LinearLayout.VERTICAL);
        body.setPadding(0, dp(10), 0, dp(4));
        scroll.addView(body);
        int dialogHeight = (int) (getResources().getDisplayMetrics().heightPixels * (isLandscape() ? 0.56 : 0.50));
        dialogHeight = Math.max(dp(260), Math.min(dialogHeight, dp(420)));
        wrapper.addView(scroll, new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, dialogHeight));

        // 设置页
        LinearLayout settingsPage = new LinearLayout(this);
        settingsPage.setOrientation(LinearLayout.VERTICAL);
        body.addView(settingsPage);
        addSectionTitle(settingsPage, "解密方式");
        RadioGroup modeGroup = new RadioGroup(this);
        RadioButton modeLocal = new RadioButton(this);
        modeLocal.setText("本地离线解密（Local Offline，默认）");
        modeLocal.setId(View.generateViewId());
        RadioButton modeClient = new RadioButton(this);
        modeClient.setText("客户端协同解密（Client-Assisted，需运行 QQ 音乐）");
        modeClient.setId(View.generateViewId());
        modeGroup.addView(modeLocal); modeGroup.addView(modeClient);
        modeGroup.check(decryptMode == 1 ? modeClient.getId() : modeLocal.getId());
        settingsPage.addView(modeGroup);
        addHintText(settingsPage, "独立调用本机 QQ 音乐的解码组件完成转换，无需启动客户端；客户端协同由运行中的 QQ 音乐客户端完成转换。以上两种方式仅用于 QQ 音乐文件；酷狗、网易云、酷我、喜马拉雅等格式使用内置离线解密，无需启动任何客户端。");
        addHintText(settingsPage, "提示：安卓版内置离线解密支持酷狗、网易云、酷我、喜马拉雅/虾米；QQ 音乐加密格式需要 Windows 版 QQ 音乐组件，请在 Windows 版中转换。");
        addDivider(settingsPage);
        addSectionTitle(settingsPage, "文件名格式");
        RadioGroup fmtGroup = new RadioGroup(this);
        RadioButton f0 = new RadioButton(this); f0.setText("歌词+歌曲"); f0.setId(View.generateViewId());
        RadioButton f1 = new RadioButton(this); f1.setText("歌手+歌名"); f1.setId(View.generateViewId());
        RadioButton f2 = new RadioButton(this); f2.setText("歌名+歌手"); f2.setId(View.generateViewId());
        fmtGroup.addView(f0); fmtGroup.addView(f1); fmtGroup.addView(f2);
        fmtGroup.check(nameFormat == 0 ? f0.getId() : (nameFormat == 1 ? f1.getId() : f2.getId()));
        settingsPage.addView(fmtGroup);
        TextView sampleText = new TextView(this);
        styleText(sampleText, cFgDim, 12, Typeface.NORMAL);
        settingsPage.addView(sampleText);
        CheckBox skipBox = new CheckBox(this);
        skipBox.setText("跳过已存在的文件");
        skipBox.setTextColor(cFg);
        skipBox.setChecked(skipExisting);
        settingsPage.addView(skipBox);
        addDivider(settingsPage);
        addHintBox(settingsPage, "如果 QQ 音乐转换失败，可能是因为下载的音质是臻品全景声或臻品母带，改为 SQ 无损或 Hi-Res 无损等普通音质就可以解决；其他音乐平台也一样。");
        TextView formats = new TextView(this);
        styleText(formats, cFgDim, 12, Typeface.NORMAL);
        formats.setText("支持格式：" + Decryptor.supportedSuffixes());
        formats.setPadding(0, dp(8), 0, dp(4));
        settingsPage.addView(formats);
        addHintText(settingsPage, "本软件只保留格式转换功能，不下载封面、歌词、MV。");

        // 帮助页
        LinearLayout helpPage = new LinearLayout(this);
        helpPage.setOrientation(LinearLayout.VERTICAL);
        helpPage.setVisibility(View.GONE);
        body.addView(helpPage);
        addSectionTitle(helpPage, "帮助");
        addHintBox(helpPage, "有问题请联系邮箱：z18126222832@icloud.com");
        addHintText(helpPage, "如遇到转换失败或其他问题，请通过邮箱联系 Zero Open Music 作者；联系时请说明具体问题，方便定位和修复。");
        Button checkUpdate = new Button(this); checkUpdate.setText("检查更新"); styleSmallButton(checkUpdate, true);
        TextView updateMsg = new TextView(this);
        styleText(updateMsg, cFgDim, 12, Typeface.NORMAL);
        LinearLayout updRow = new LinearLayout(this); updRow.setOrientation(LinearLayout.HORIZONTAL);
        updRow.setPadding(0, dp(10), 0, 0);
        updRow.addView(checkUpdate); updRow.addView(updateMsg, new LinearLayout.LayoutParams(0, ViewGroup.LayoutParams.WRAP_CONTENT, 1f));
        checkUpdate.setOnClickListener(v -> updateChecker.check(true, msg -> ui.post(() -> updateMsg.setText(msg))));
        helpPage.addView(updRow);

        tabSettings.setOnClickListener(v -> {
            settingsPage.setVisibility(View.VISIBLE); helpPage.setVisibility(View.GONE);
            styleSmallButton(tabSettings, true); styleSmallButton(tabHelp, false);
        });
        tabHelp.setOnClickListener(v -> {
            settingsPage.setVisibility(View.GONE); helpPage.setVisibility(View.VISIBLE);
            styleSmallButton(tabSettings, false); styleSmallButton(tabHelp, true);
        });
        modeGroup.setOnCheckedChangeListener((group, id) -> {
            decryptMode = id == modeClient.getId() ? 1 : 0;
            prefs.edit().putInt("decrypt_mode", decryptMode).apply();
        });
        fmtGroup.setOnCheckedChangeListener((group, id) -> {
            nameFormat = id == f0.getId() ? 0 : (id == f1.getId() ? 1 : 2);
            prefs.edit().putInt("name_format", nameFormat).apply();
            updateSample(sampleText);
        });
        skipBox.setOnCheckedChangeListener((buttonView, isChecked) -> {
            skipExisting = isChecked; prefs.edit().putBoolean("skip_existing", skipExisting).apply();
        });
        updateSample(sampleText);

        Button ok = new Button(this); ok.setText("确定"); styleButton(ok, true);
        ok.setOnClickListener(v -> dialog.dismiss());
        LinearLayout footer = new LinearLayout(this);
        footer.setGravity(Gravity.END);
        footer.addView(ok, new LinearLayout.LayoutParams(dp(88), ViewGroup.LayoutParams.WRAP_CONTENT));
        wrapper.addView(footer);

        dialog.setView(wrapper);
        dialog.setCanceledOnTouchOutside(true);
        dialog.show();
        if (dialog.getWindow() != null) {
            dialog.getWindow().setBackgroundDrawable(roundRect(cBg, cBorder, 8));
            dialog.getWindow().setLayout((int) (getResources().getDisplayMetrics().widthPixels * (isLandscape() ? 0.62 : 0.92)), ViewGroup.LayoutParams.WRAP_CONTENT);
        }
    }

    private boolean isLandscape() { return getResources().getConfiguration().orientation == Configuration.ORIENTATION_LANDSCAPE; }

    private void updateSample(TextView sampleText) {
        if (files.isEmpty()) {
            sampleText.setText("命名示例：选好文件后这里会显示预览");
        } else {
            InputFile f = files.get(0);
            String preview = FileNaming.formatStem(FileNaming.completeBaseName(f.name), nameFormat, true);
            sampleText.setText("命名示例：" + preview);
        }
    }
    private void addSectionTitle(LinearLayout parent, String text) {
        TextView tv = new TextView(this);
        styleText(tv, cFg, 14, Typeface.BOLD);
        tv.setText(text);
        tv.setPadding(0, dp(6), 0, dp(2));
        parent.addView(tv);
    }
    private void addHintText(LinearLayout parent, String text) {
        TextView tv = new TextView(this);
        styleText(tv, cFgDim, 12, Typeface.NORMAL);
        tv.setText(text);
        tv.setPadding(dp(4), dp(3), dp(4), dp(3));
        parent.addView(tv);
    }
    private void addHintBox(LinearLayout parent, String text) {
        TextView tv = new TextView(this);
        styleText(tv, cFg, 12, Typeface.NORMAL);
        tv.setText(text);
        tv.setPadding(dp(9), dp(8), dp(9), dp(8));
        tv.setBackground(roundRect(cSubtle, cBorder, 6));
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, ViewGroup.LayoutParams.WRAP_CONTENT);
        lp.setMargins(0, dp(4), 0, dp(4));
        parent.addView(tv, lp);
    }
    private void addDivider(LinearLayout parent) {
        View v = new View(this);
        v.setBackgroundColor(cBorder);
        LinearLayout.LayoutParams lp = new LinearLayout.LayoutParams(ViewGroup.LayoutParams.MATCH_PARENT, dp(1));
        lp.setMargins(0, dp(8), 0, dp(4));
        parent.addView(v, lp);
    }

    @Override
    public void onBackPressed() {
        if (running) {
            new AlertDialog.Builder(this)
                    .setTitle("正在转换")
                    .setMessage("转换正在进行中，确定要退出吗？")
                    .setNegativeButton("继续转换", null)
                    .setPositiveButton("退出", (d, w) -> { cancelRequested.set(true); finish(); })
                    .show();
        } else {
            super.onBackPressed();
        }
    }

    @Override
    protected void onDestroy() {
        super.onDestroy();
        cancelRequested.set(true);
    }
}
