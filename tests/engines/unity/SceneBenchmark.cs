using System;
using System.Collections;
using System.Diagnostics;
using System.Globalization;
using System.IO;
using NUnit.Framework;
using UnityEngine;
using UnityEngine.SceneManagement;
using UnityEngine.TestTools;

// Only included in a benchmark Player. Keep scene setup, warm-up and output outside the measured frames.
public sealed class MullionSceneBenchmark
{
    [UnityTest]
    public IEnumerator FrameTimes()
    {
        string scene = Environment.GetEnvironmentVariable("MULLION_UNITY_SCENE");
        int index = SceneUtility.GetBuildIndexByScenePath(scene);
        Assert.That(index, Is.GreaterThanOrEqualTo(0), scene);
        yield return SceneManager.LoadSceneAsync(index, LoadSceneMode.Single);
        QualitySettings.vSyncCount = 0;
        Application.targetFrameRate = -1;
        var ticks = new long[601];
        for (int i = 0; i < 120; ++i)
            yield return null;
        Assert.That(SceneManager.GetActiveScene().buildIndex, Is.EqualTo(index));
        Assert.That(Camera.allCamerasCount, Is.Positive, "Scene has no active camera");
        for (int i = 0; i < ticks.Length; ++i)
        {
            yield return null;
            ticks[i] = Stopwatch.GetTimestamp();
        }
        Assert.That(SceneManager.GetActiveScene().buildIndex, Is.EqualTo(index));
        string output = Environment.GetEnvironmentVariable("MULLION_UNITY_OUT");
        using var file = new StreamWriter(Path.Combine(output, "frame-ms.txt"));
        for (int i = 1; i < ticks.Length; ++i)
            file.WriteLine(((ticks[i] - ticks[i - 1]) * 1000.0 / Stopwatch.Frequency).ToString("R", CultureInfo.InvariantCulture));
    }
}
