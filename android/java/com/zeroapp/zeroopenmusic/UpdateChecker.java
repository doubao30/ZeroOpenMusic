package com.zeroapp.zeroopenmusic;

import android.app.Activity;
import android.app.AlertDialog;
import android.content.Intent;
import android.net.Uri;
import android.os.Handler;
import android.os.Looper;
import android.widget.Toast;

import org.json.JSONArray;
import org.json.JSONObject;

import java.io.BufferedReader;
import java.io.InputStream;
import java.io.InputStreamReader;
import java.net.HttpURLConnection;
import java.net.URL;
import java.nio.charset.StandardCharsets;

/** Android 安装版启动更新检查：访问 GitHub 仓库最新 Release，Gitee 优先下载，失败回退 GitHub。 */
public final class UpdateChecker {
    private static final String OWNER = "doubao30";
    private static final String REPO = "ZeroOpenMusic";
    private static final String GITEE_REPO = "zeroapp/ZeroOpenMusic";
    private final Activity activity;
    private final Handler mainHandler = new Handler(Looper.getMainLooper());
    private final String currentVersion;
    private boolean checking = false;

    public interface OnStatus { void onStatus(String message); }

    public UpdateChecker(Activity activity) {
        this.activity = activity;
        this.currentVersion = BuildConfig.VERSION_NAME;
    }

    public void checkAtStartup() { check(false, null); }

    public void check(boolean manual, OnStatus status) {
        if (checking) return;
        checking = true;
        if (status != null) status.onStatus("检查中…");
        new Thread(() -> {
            String error = null;
            try {
                URL url = new URL("https://api.github.com/repos/" + OWNER + "/" + REPO + "/releases/latest");
                HttpURLConnection conn = (HttpURLConnection) url.openConnection();
                conn.setConnectTimeout(12000);
                conn.setReadTimeout(12000);
                conn.setRequestProperty("User-Agent", "ZeroOpenMusic/" + currentVersion);
                conn.setRequestProperty("Accept", "application/vnd.github+json");
                int code = conn.getResponseCode();
                InputStream stream = code >= 200 && code < 300 ? conn.getInputStream() : conn.getErrorStream();
                StringBuilder sb = new StringBuilder();
                if (stream != null) {
                    try (BufferedReader br = new BufferedReader(new InputStreamReader(stream, StandardCharsets.UTF_8))) {
                        String line; while ((line = br.readLine()) != null) sb.append(line).append('\n');
                    }
                }
                conn.disconnect();
                if (code != 200) throw new IllegalStateException("HTTP " + code);
                JSONObject root = new JSONObject(sb.toString());
                String version = normalize(root.optString("tag_name", root.optString("name", "")));
                String body = root.optString("body", "");
                String githubApk = "";
                JSONArray assets = root.optJSONArray("assets");
                if (assets != null) {
                    for (int i = 0; i < assets.length(); i++) {
                        JSONObject a = assets.optJSONObject(i);
                        if (a == null) continue;
                        String name = a.optString("name", "");
                        if (name.toLowerCase().endsWith(".apk")) {
                            githubApk = a.optString("browser_download_url", a.optString("download_url", ""));
                            if (!githubApk.isEmpty()) break;
                        }
                    }
                }
                if (version.isEmpty()) throw new IllegalStateException("版本号缺失");
                final String fVersion = version;
                final String fNotes = cleanNotes(body);
                final String fGitee = "https://gitee.com/" + GITEE_REPO + "/releases/download/v" + version + "/ZeroOpenMusic_v" + version + "-android.apk";
                final String fGithub = !githubApk.isEmpty() ? githubApk : "https://github.com/" + OWNER + "/" + REPO + "/releases/download/v" + version + "/ZeroOpenMusic_v" + version + "-android.apk";
                final boolean newer = versionGreater(version, currentVersion);
                mainHandler.post(() -> {
                    checking = false;
                    if (newer) {
                        if (status != null) status.onStatus("发现新版本 v" + fVersion);
                        showDialog(fVersion, fNotes, fGitee, fGithub);
                    } else {
                        if (status != null) status.onStatus("当前已是最新版本 v" + currentVersion);
                        if (manual) Toast.makeText(activity, "当前已是最新版本 v" + currentVersion, Toast.LENGTH_SHORT).show();
                    }
                });
            } catch (Exception e) {
                error = e.getMessage();
                final String msg = error == null ? "网络异常" : error;
                mainHandler.post(() -> {
                    checking = false;
                    if (status != null) status.onStatus("检查更新失败，可稍后重试");
                    if (manual) Toast.makeText(activity, "检查更新失败：" + msg, Toast.LENGTH_LONG).show();
                });
            }
        }, "zero-update-check").start();
    }

    private void showDialog(String version, String notes, String giteeUrl, String githubUrl) {
        String message = "当前版本 v" + currentVersion + "  →  最新版本 v" + version
                + "\n\n更新内容：\n" + (notes.isEmpty() ? "新版本已发布，修复了已知问题并改进体验。" : notes)
                + "\n\n下载优先使用 Gitee，Gitee 不可用时自动改用 GitHub。";
        new AlertDialog.Builder(activity)
                .setTitle("发现新版本 v" + version)
                .setMessage(message)
                .setNegativeButton("稍后", null)
                .setPositiveButton("立即更新", (d, w) -> openPreferredDownload(giteeUrl, githubUrl))
                .show();
    }

    private void openPreferredDownload(String giteeUrl, String githubUrl) {
        new Thread(() -> {
            boolean giteeOk = canReach(giteeUrl);
            String target = giteeOk ? giteeUrl : githubUrl;
            mainHandler.post(() -> {
                try {
                    Intent intent = new Intent(Intent.ACTION_VIEW, Uri.parse(target));
                    intent.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK);
                    activity.startActivity(intent);
                } catch (Exception e) {
                    Toast.makeText(activity, "无法打开下载页面，请手动访问仓库 Release", Toast.LENGTH_LONG).show();
                }
            });
        }, "zero-update-probe").start();
    }

    private static boolean canReach(String urlString) {
        HttpURLConnection conn = null;
        try {
            URL url = new URL(urlString);
            conn = (HttpURLConnection) url.openConnection();
            conn.setConnectTimeout(6000);
            conn.setReadTimeout(6000);
            conn.setRequestMethod("GET");
            conn.setRequestProperty("User-Agent", "ZeroOpenMusic-Android");
            conn.setRequestProperty("Range", "bytes=0-0");
            int code = conn.getResponseCode();
            return code >= 200 && code < 400;
        } catch (Exception e) {
            return false;
        } finally {
            if (conn != null) conn.disconnect();
        }
    }

    private static String normalize(String version) {
        String v = version == null ? "" : version.trim();
        while (v.startsWith("v") || v.startsWith("V")) v = v.substring(1);
        int dash = v.indexOf('-');
        return dash >= 0 ? v.substring(0, dash).trim() : v;
    }

    private static boolean versionGreater(String a, String b) {
        String[] pa = normalize(a).split("\\.");
        String[] pb = normalize(b).split("\\.");
        int n = Math.max(pa.length, pb.length);
        for (int i = 0; i < n; i++) {
            int va = i < pa.length ? parseIntSafe(pa[i]) : 0;
            int vb = i < pb.length ? parseIntSafe(pb[i]) : 0;
            if (va != vb) return va > vb;
        }
        return false;
    }
    private static int parseIntSafe(String s) { try { return Integer.parseInt(s.trim()); } catch (Exception e) { return 0; } }

    private static String cleanNotes(String markdown) {
        if (markdown == null) return "";
        StringBuilder out = new StringBuilder();
        String[] lines = markdown.replace("\r", "").split("\n");
        for (String raw : lines) {
            String line = raw.trim();
            if (line.isEmpty()) { if (out.length() > 0 && out.charAt(out.length() - 1) != '\n') out.append('\n'); continue; }
            String clean = line.replace("**", "").replace("__", "").replace("`", "");
            if (clean.startsWith("### ")) clean = "【" + clean.substring(4).trim() + "】";
            else if (clean.startsWith("## ")) clean = "【" + clean.substring(3).trim() + "】";
            else if (clean.startsWith("# ")) clean = clean.substring(2).trim();
            else if (clean.startsWith("- ") || clean.startsWith("* ")) clean = "• " + clean.substring(2).trim();
            else if (clean.startsWith("|")) continue;
            out.append(clean).append('\n');
        }
        return out.toString().trim();
    }
}
