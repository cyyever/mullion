using System;
using System.IO;
using System.Xml;
using NUnit.Framework.Interfaces;
using UnityEngine;
using UnityEngine.TestRunner;

#if UNITY_EDITOR
using System.Linq;
using UnityEditor;
using UnityEditor.TestTools;
using UnityEngine.TestTools;

[assembly: TestPlayerBuildModifier(typeof(MullionBuild))]
[assembly: PostBuildCleanup(typeof(MullionBuild))]

// The Editor builds the tests. The Mac test runner launches the Windows Player later in its own Wine.
public sealed class MullionBuild : ITestPlayerBuildModifier, IPostBuildCleanup
{
    static string player;

    public BuildPlayerOptions ModifyOptions(BuildPlayerOptions options)
    {
        player = Environment.GetEnvironmentVariable("MULLION_UNITY_PLAYER");
        if (string.IsNullOrEmpty(player))
            return options;
        options.options &= ~(BuildOptions.AutoRunPlayer | BuildOptions.ConnectToHost);
        options.options |= BuildOptions.Development;
        options.locationPathName = player;
        string scene = Environment.GetEnvironmentVariable("MULLION_UNITY_SCENE");
        if (!string.IsNullOrEmpty(scene))
            options.scenes = options.scenes.Append(scene).Distinct().ToArray();
        return options;
    }

    public void Cleanup()
    {
        if (!string.IsNullOrEmpty(player))
            EditorApplication.delayCall += () => EditorApplication.Exit(File.Exists(player) ? 0 : 1);
    }
}
#else
[assembly: TestRunCallback(typeof(MullionResults))]

public sealed class MullionResults : ITestRunCallback
{
    public void RunStarted(ITest tests) { }
    public void TestStarted(ITest test) { }
    public void TestFinished(ITestResult result) { }

    public void RunFinished(ITestResult result)
    {
        string output = Environment.GetEnvironmentVariable("MULLION_UNITY_OUT");
        var report = result.ToXml(true);
        report.AddAttribute("unity", Application.unityVersion);
#if ENABLE_IL2CPP
        report.AddAttribute("scripting", "IL2CPP");
#elif ENABLE_MONO
        report.AddAttribute("scripting", "Mono2x");
#endif
        report.AddAttribute("graphics", SystemInfo.graphicsDeviceType.ToString());
        report.AddAttribute("threading", SystemInfo.renderingThreadingMode.ToString());
        report.AddAttribute("renderer", SystemInfo.graphicsDeviceName);
        report.AddAttribute("resolution", $"{Screen.width}x{Screen.height}");
        using (var writer = XmlWriter.Create(Path.Combine(output, "results.xml"), new XmlWriterSettings { Indent = true }))
            report.WriteTo(writer);
        Application.Quit(result.FailCount == 0 ? 0 : 1);
    }
}
#endif
