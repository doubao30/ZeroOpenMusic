package com.zeroapp.zeroopenmusic;

import java.io.File;
import java.util.Locale;

/** 与桌面版 FileNaming.cpp 一致的文件名重排规则。 */
public final class FileNaming {
    private FileNaming() {}
    private static final String SEP = " - ";

    public static String[] formatLabels() {
        return new String[]{"歌词+歌曲", "歌手+歌名", "歌名+歌手"};
    }

    public static String stripQualitySuffix(String stem) {
        String[] known = {"EM","H","L","S","SQ","HQ","F","M","EG"};
        int index = stem.lastIndexOf('_');
        if (index <= 0 || index + 1 >= stem.length()) return stem;
        String tail = stem.substring(index + 1);
        if (tail.length() > 3) return stem;
        String up = tail.toUpperCase(Locale.ROOT);
        for (String k : known) if (k.equals(up)) return stem.substring(0, index);
        return stem;
    }

    public static String formatStem(String stem, int format, boolean artistFirst) {
        String clean = stripQualitySuffix(stem.trim());
        int separator = clean.indexOf(SEP);
        if (separator <= 0) return clean;
        String first = clean.substring(0, separator).trim();
        String second = clean.substring(separator + SEP.length()).trim();
        if (first.isEmpty() || second.isEmpty()) return clean;
        String title = artistFirst ? second : first;
        String artist = artistFirst ? first : second;
        if (format == 2) return title + SEP + artist;
        return artist + SEP + title;
    }

    public static String completeBaseName(String fileName) {
        int slash = Math.max(fileName.lastIndexOf('/'), fileName.lastIndexOf('\\'));
        if (slash >= 0) fileName = fileName.substring(slash + 1);
        int dot = fileName.lastIndexOf('.');
        return dot > 0 ? fileName.substring(0, dot) : fileName;
    }

    public static String targetFileName(File sourceFile, String displayName, Decryptor.Kind kind, int format) {
        String ext = Decryptor.extensionFor(sourceFile, kind);
        if (ext.isEmpty()) return "";
        boolean artistFirst = kind != Decryptor.Kind.QQ && kind != Decryptor.Kind.UNSUPPORTED;
        String stem = formatStem(completeBaseName(displayName), format, artistFirst);
        return stem + ext;
    }
}
