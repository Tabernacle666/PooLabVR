namespace Oasis.Control;
public enum Operation { Pull, Compile, Run, PullCompileRun, Stop }
public sealed record TeamConfig(string Branch, string Path);
public sealed record CommitInfo(string Sha, string Title, string Date);
public sealed record TeamSnapshot(TeamConfig Team, string? Local, string? Remote, string? Built, string? Tested, string Status, IReadOnlyList<CommitInfo> Commits, string? Error = null);
public sealed record ConsoleEvent(DateTimeOffset Time, string Branch, string Text, bool Error = false);
public sealed record CommandResult(int ExitCode, string? Revision = null);
public static class Teams {
 public static readonly string[] Names = ["audio","capacites","culture-1994","ergo","level-design","moteur","nature","objets-1994","outils","urbanisme","vegetation","vehicules"];
}
