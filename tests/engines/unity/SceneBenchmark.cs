using System;
using System.Collections;
using System.Collections.Generic;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using System.Security.Cryptography;
using NUnit.Framework;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;

// Only included in a benchmark Player. Keep scene setup, warm-up and output outside the measured frames.
public sealed class MullionSceneBenchmark
{
    static readonly WaitForEndOfFrame EndOfFrame = new WaitForEndOfFrame();

    static string FormatDouble(double value) => value.ToString("R", CultureInfo.InvariantCulture);

    static string FormatList(List<double> values)
    {
        var parts = new string[values.Count];
        for (int i = 0; i < values.Count; ++i)
            parts[i] = FormatDouble(values[i]);
        return "[" + string.Join(",", parts) + "]";
    }

    [UnityTest]
    public IEnumerator FrameTimes()
    {
        string scene = Environment.GetEnvironmentVariable("MULLION_UNITY_SCENE");
        int index = SceneUtility.GetBuildIndexByScenePath(scene);
        Assert.That(index, Is.GreaterThanOrEqualTo(0), scene);
        yield return SceneManager.LoadSceneAsync(index, LoadSceneMode.Single);
        QualitySettings.vSyncCount = 0;
        Application.targetFrameRate = -1;

        var warmupTicks = new long[121];
        for (int i = 0; i < warmupTicks.Length; ++i)
        {
            yield return null;
            warmupTicks[i] = Stopwatch.GetTimestamp();
        }
        double warmupMaxMs = 0.0;
        for (int i = 1; i < warmupTicks.Length; ++i)
        {
            double dt = (warmupTicks[i] - warmupTicks[i - 1]) * 1000.0 / Stopwatch.Frequency;
            if (dt > warmupMaxMs)
                warmupMaxMs = dt;
        }

        Assert.That(SceneManager.GetActiveScene().buildIndex, Is.EqualTo(index));
        Assert.That(Camera.allCamerasCount, Is.Positive, "Scene has no active camera");

        var ticks = new long[601];
        var cpuMainMs = new List<double>(600);
        var cpuRenderMs = new List<double>(600);
        var gpuMs = new List<double>(600);
        var timing = new FrameTiming[1];
        for (int i = 0; i < ticks.Length; ++i)
        {
            yield return null;
            ticks[i] = Stopwatch.GetTimestamp();
            if (i > 0)
            {
                FrameTimingManager.CaptureFrameTimings();
                if (FrameTimingManager.GetLatestTimings(1, timing) > 0)
                {
                    if (timing[0].cpuMainThreadFrameTime > 0.0)
                        cpuMainMs.Add(timing[0].cpuMainThreadFrameTime);
                    if (timing[0].cpuRenderThreadFrameTime > 0.0)
                        cpuRenderMs.Add(timing[0].cpuRenderThreadFrameTime);
                    if (timing[0].gpuFrameTime > 0.0)
                        gpuMs.Add(timing[0].gpuFrameTime);
                }
            }
        }
        Assert.That(SceneManager.GetActiveScene().buildIndex, Is.EqualTo(index));

        // Capture one rendered frame after timing so visual failures cannot pass as fast runs.
        yield return EndOfFrame;
        Texture2D shot = ScreenCapture.CaptureScreenshotAsTexture();
        string frameSha256 = "";
        double nonzeroRatio = 0.0;
        double meanLuma = 0.0;
        string output = Environment.GetEnvironmentVariable("MULLION_UNITY_OUT");
        try
        {
            Color32[] pixels = shot.GetPixels32();
            int nonzero = 0;
            double lumaSum = 0.0;
            var raw = new byte[pixels.Length * 4];
            for (int i = 0; i < pixels.Length; ++i)
            {
                Color32 px = pixels[i];
                raw[i * 4] = px.r;
                raw[i * 4 + 1] = px.g;
                raw[i * 4 + 2] = px.b;
                raw[i * 4 + 3] = px.a;
                if ((px.r | px.g | px.b) != 0)
                    ++nonzero;
                lumaSum += (0.2126 * px.r + 0.7152 * px.g + 0.0722 * px.b) / 255.0;
            }
            if (pixels.Length > 0)
            {
                nonzeroRatio = (double)nonzero / pixels.Length;
                meanLuma = lumaSum / pixels.Length;
            }
            using (var sha = SHA256.Create())
                frameSha256 = BitConverter.ToString(sha.ComputeHash(raw)).Replace("-", "").ToLowerInvariant();
            File.WriteAllBytes(Path.Combine(output, "frame.png"), shot.EncodeToPNG());
        }
        finally
        {
            UnityEngine.Object.Destroy(shot);
        }

        using (var file = new StreamWriter(Path.Combine(output, "frame-ms.txt")))
        {
            for (int i = 1; i < ticks.Length; ++i)
                file.WriteLine(FormatDouble((ticks[i] - ticks[i - 1]) * 1000.0 / Stopwatch.Frequency));
        }

        string metrics = "{"
            + "\"warmup_max_ms\":" + FormatDouble(warmupMaxMs) + ","
            + "\"cpu_main_ms\":" + FormatList(cpuMainMs) + ","
            + "\"cpu_render_ms\":" + FormatList(cpuRenderMs) + ","
            + "\"gpu_ms\":" + FormatList(gpuMs) + ","
            + "\"frame_capture\":{"
            + "\"sha256\":\"" + frameSha256 + "\","
            + "\"nonzero_ratio\":" + FormatDouble(nonzeroRatio) + ","
            + "\"mean_luma\":" + FormatDouble(meanLuma)
            + "}}\n";
        File.WriteAllText(Path.Combine(output, "frame-metrics.json"), metrics);
    }
}
