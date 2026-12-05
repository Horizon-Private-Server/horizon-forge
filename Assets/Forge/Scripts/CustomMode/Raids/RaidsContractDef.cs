using System;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Text;
using UnityEngine;
using UnityEngine.Serialization;

public enum RaidsContractType : ushort
{
    Kill,
    RaidCompletion,
    Task
}

[AddComponentMenu("Forge/Raids/Raids Contract Definition")]
[DisallowMultipleComponent]
public class RaidsContractDef : MonoBehaviour
{
    public RaidsContractType Type = RaidsContractType.Kill;
    public List<RaidsMobDef> MobDefinitions = new List<RaidsMobDef>();

    [Range(1, 99), Tooltip("Minimum displayed Hero level of the host required to offer this count-based contract.")]
    public int MinHeroLevel = 1;
    [Min(1)] public int MinCount = 10;
    [Min(1)] public int MaxCount = 1000;
    [Min(1), Tooltip("Required counts advance from Min Count by this amount. If Max Count is not on this sequence, the last smaller count is used.")]
    public int CountIncrement = 1;
    [Min(0), Tooltip("Curve applied to the required count normalized between Min Count (0) and Max Count (1), then mapped back to that count range before multiplying reward rates. 1 is linear; above 1 lowers intermediate rewards; between 0 and 1 raises them. 0 jumps to maximum reward above Min Count. Endpoint rewards stay fixed. Weapon XP is 30% of whole Hero XP.")]
    public float RewardRamp = 1;
    [Range(-4, 4), Tooltip("Bias based on the party's average displayed Hero level (1-99). Positive: low levels favor lower counts, high levels favor higher counts. 0: uniform. Negative: reverses the bias. Level 50 is always uniform. Party size does not affect the bias.")]
    public float PartyHeroLevelRamp = 1;
    [Min(0), Tooltip("Hero XP multiplier applied to the count after the normalized reward curve.")]
    public float BaseXpPerCount = 1;
    [Min(0), Tooltip("Class XP multiplier applied to the count after the normalized reward curve.")]
    public float BaseClassXpPerCount = 0;
    [Min(0), Tooltip("Bolt multiplier applied to the count after the normalized reward curve.")]
    public float BaseBoltsPerCount = 1;

    [Range(0, 1), Tooltip("Fraction of the total reward reserved for meeting the speed target. 0.75 awards 25% for completion and the remaining 75% for speed. A disabled target awards the full total on completion.")]
    public float BonusRewardFactor = 0.75f;

    public RaidsCompletionContractDifficulty[] Difficulties = {
        new RaidsCompletionContractDifficulty(), new RaidsCompletionContractDifficulty(), new RaidsCompletionContractDifficulty(),
        new RaidsCompletionContractDifficulty(), new RaidsCompletionContractDifficulty()
    };

    public string Name => gameObject.name;
    public string ExportName => Name.MaxLength(31);

    public ushort GetMobMask(List<RaidsMobDef> mobs)
    {
        if (string.IsNullOrWhiteSpace(ExportName) || ExportName.Any(char.IsControl))
            throw new InvalidOperationException("Contract rules must have a nonempty name without control characters.");
        if (Encoding.UTF8.GetByteCount(ExportName) > 31)
            throw new InvalidOperationException($"{Name}: exported contract rule name exceeds 31 UTF-8 bytes.");
        if (Type == RaidsContractType.RaidCompletion)
        {
            if (float.IsNaN(BonusRewardFactor) || float.IsInfinity(BonusRewardFactor) || BonusRewardFactor < 0 || BonusRewardFactor > 1)
                throw new InvalidOperationException($"{Name}: bonus reward factor must be finite and between 0 and 1.");
            if (Difficulties == null || Difficulties.Length != 5)
                throw new InvalidOperationException($"{Name}: completion contracts require five difficulty definitions.");
            for (var i = 0; i < Difficulties.Length; ++i)
            {
                var difficulty = Difficulties[i];
                if (difficulty == null)
                    throw new InvalidOperationException($"{Name}: completion difficulty definitions cannot be null.");
                for (var partySize = 1; partySize <= 5; ++partySize)
                    difficulty.GetTargetTimeSeconds(RaidsCompletionContractDifficulty.GetDefaults(i).TargetTimeMinutes, partySize);
            }
            return 0;
        }
        if (Type != RaidsContractType.Kill && Type != RaidsContractType.Task)
            throw new InvalidOperationException($"{Name}: unsupported contract type.");
        if (Type == RaidsContractType.Kill && (MobDefinitions == null || MobDefinitions.Count == 0))
            throw new InvalidOperationException($"{Name}: kill contracts must include at least one mob definition.");
        if (MinHeroLevel < 1 || MinHeroLevel > 99)
            throw new InvalidOperationException($"{Name}: minimum host Hero level must be between 1 and 99.");
        ValidateCountScaling(MinCount, MaxCount, CountIncrement, RewardRamp, PartyHeroLevelRamp);
        if (new[] { BaseXpPerCount, BaseBoltsPerCount, BaseClassXpPerCount }.Any(x => float.IsNaN(x) || float.IsInfinity(x) || x < 0))
            throw new InvalidOperationException($"{Name}: reward rates must be finite and nonnegative.");

        if (Type == RaidsContractType.Task) return 0;

        ushort mask = 0;
        foreach (var mob in MobDefinitions)
        {
            var index = mob ? mobs.IndexOf(mob) : -1;
            if (index < 0 || index >= 16)
                throw new InvalidOperationException($"{Name}: contract rule references a missing mob definition or one outside the map's enabled export list.");
            mask |= (ushort)(1 << index);
        }
        return mask;
    }

    public static void ValidateCountScaling(int minCount, int maxCount, int increment, float rewardRamp, float heroLevelRamp)
    {
        if (minCount < 1 || maxCount < minCount || maxCount > ushort.MaxValue)
            throw new InvalidOperationException("Counts must be ordered and between 1 and 65535.");
        if (increment < 1 || increment > ushort.MaxValue)
            throw new InvalidOperationException("Count increment must be between 1 and 65535.");
        if (float.IsNaN(rewardRamp) || float.IsInfinity(rewardRamp) || rewardRamp < 0)
            throw new InvalidOperationException("Reward ramp must be finite and nonnegative.");
        if (float.IsNaN(heroLevelRamp) || float.IsInfinity(heroLevelRamp) || heroLevelRamp < -4 || heroLevelRamp > 4)
            throw new InvalidOperationException("Party Hero level ramp must be finite and between -4 and 4.");
    }

    // Keep these calculations in sync with RaidsContractStore.GetTargetCount on the server.
    public static double GetCountRollExponent(double averageHeroLevel, float heroLevelRamp)
    {
        var level = Math.Max(1, Math.Min(99, averageHeroLevel));
        return Math.Pow(2, -heroLevelRamp * (2 * (level - 1) / 98.0 - 1));
    }

    public static int GetTargetCount(int minCount, int maxCount, int increment, double roll, double averageHeroLevel, float heroLevelRamp)
    {
        var steps = (maxCount - minCount) / increment;
        var progress = Math.Pow(Math.Max(0, Math.Min(1, roll)), GetCountRollExponent(averageHeroLevel, heroLevelRamp));
        var step = Math.Min(steps, (int)Math.Floor(progress * (steps + 1)));
        return minCount + step * increment;
    }

    // Keep the normalized reward curve in sync with RaidsContractRule.GetRewardCount on the server.
    public static double GetRewardCount(int count, int minCount, int maxCount, float ramp)
    {
        // Preserve exact endpoints, including fixed-count contracts and the zero-ramp limit.
        if (count <= minCount || maxCount <= minCount) return minCount;
        if (count >= maxCount) return maxCount;
        if (ramp == 1) return count;
        var normalized = (double)(count - minCount) / (maxCount - minCount);
        return minCount + (maxCount - minCount) * Math.Pow(normalized, ramp);
    }

    public static uint GetCountReward(int count, int minCount, int maxCount, float ramp, float rate)
    {
        return (uint)Math.Max(0, Math.Min(uint.MaxValue, GetRewardCount(count, minCount, maxCount, ramp) * rate));
    }

    public void Write(BinaryWriter writer, List<RaidsMobDef> mobs, RaidsModeData raidsData = null)
    {
        var mask = GetMobMask(mobs);
        if (Type == RaidsContractType.RaidCompletion && (raidsData == null || raidsData.MissionType != RaidsModeData.RAIDS_MISSION_TYPES.Raid))
            throw new InvalidOperationException($"{Name}: completion contracts require raid mode data to resolve travel and Class XP rewards.");
        
        writer.Write((ushort)Type);
        writer.Write(mask);
        writer.WriteString(ExportName, 32);
        if (Type == RaidsContractType.Kill || Type == RaidsContractType.Task)
        {
            writer.Write(BaseXpPerCount);
            writer.Write(BaseBoltsPerCount);
            writer.Write(BaseClassXpPerCount);
            writer.Write((ushort)MinCount);
            writer.Write((ushort)MaxCount);
            writer.Write((uint)MinHeroLevel);
            writer.Write((uint)CountIncrement);
            writer.Write(RewardRamp);
            writer.Write(PartyHeroLevelRamp);
        }
        else
        {
            for (var i = 0; i < Difficulties.Length; ++i)
                Difficulties[i].Write(writer, RaidsCompletionContractDifficulty.GetDefaults(i, raidsData), BonusRewardFactor);
        }
    }
}

public readonly struct RaidsCompletionContractDefaults
{
    public readonly float TargetTimeMinutes;
    public readonly uint Bolts, HeroXp, WeaponXp, ClassXp;

    public RaidsCompletionContractDefaults(float minutes, uint heroXp, uint travelCost, uint classXp)
    {
        TargetTimeMinutes = minutes;
        HeroXp = heroXp;
        WeaponXp = (uint)((ulong)heroXp * 3 / 10);
        Bolts = travelCost;
        ClassXp = classXp;
    }
}

[Serializable]
public class RaidsCompletionContractDifficulty
{
    // Target times follow Sarathos; amounts are the full rewards including the speed bonus.
    private static readonly float[] TargetTimes = { 20, 15, 10, 7, 5 };
    private static readonly uint[] ExperienceRewards = { 4000, 8000, 16000, 24000, 40000 };

    [Tooltip("Total contract bolts including the speed bonus. Defaults to this difficulty's full raid travel cost.")]
    public UInt32Override TotalBolts;
    [Tooltip("Total contract Hero XP including the speed bonus.")]
    public UInt32Override TotalHeroXp;
    [Tooltip("Total contract Weapon XP including the speed bonus. Defaults to 30% of this difficulty's default total Hero XP.")]
    public UInt32Override TotalWeaponXp;
    [Tooltip("Total contract Class XP including the speed bonus. Defaults to this difficulty's normal raid completion Class XP, including its map override. This contract reward is added to the normal completion reward.")]
    public UInt32Override TotalClassXp;

    [Tooltip("Solo target in minutes. Other party sizes inherit this unless overridden. Exported as whole seconds, up to 18:12:15; positive sub-second targets round up to one second. 0 disables the time requirement.")]
    public FloatOverride TargetTimeMinutes;
    public FloatOverride TwoPlayerTargetTimeMinutes;
    public FloatOverride ThreePlayerTargetTimeMinutes;
    public FloatOverride FourPlayerTargetTimeMinutes;
    public FloatOverride FivePlayerTargetTimeMinutes;

    public static RaidsCompletionContractDefaults GetDefaults(int difficulty, RaidsModeData raidsData = null)
    {
        if (difficulty < 0 || difficulty >= TargetTimes.Length) throw new ArgumentOutOfRangeException(nameof(difficulty));
        var cost = 0;
        if (raidsData != null)
        {
            switch (difficulty)
            {
                case 0: cost = raidsData.Cost1Star; break;
                case 1: cost = raidsData.Cost2Star; break;
                case 2: cost = raidsData.Cost3Star; break;
                case 3: cost = raidsData.Cost4Star; break;
                case 4: cost = raidsData.Cost5Star; break;
            }
        }
        var classXp = raidsData != null ? raidsData.GetClassXpReward(difficulty) : RaidsModeData.DEFAULT_CLASS_XP_REWARDS[difficulty];
        return new RaidsCompletionContractDefaults(TargetTimes[difficulty], ExperienceRewards[difficulty], (uint)Math.Max(0, cost), (uint)classXp);
    }

    public float GetTargetTimeMinutes(float defaultMinutes, int partySize)
    {
        var solo = TargetTimeMinutes.GetValue(defaultMinutes);
        switch (partySize)
        {
            case 1: return solo;
            case 2: return TwoPlayerTargetTimeMinutes.GetValue(solo);
            case 3: return ThreePlayerTargetTimeMinutes.GetValue(solo);
            case 4: return FourPlayerTargetTimeMinutes.GetValue(solo);
            case 5: return FivePlayerTargetTimeMinutes.GetValue(solo);
            default: throw new ArgumentOutOfRangeException(nameof(partySize));
        }
    }

    public ushort GetTargetTimeSeconds(float defaultMinutes, int partySize)
    {
        var minutes = GetTargetTimeMinutes(defaultMinutes, partySize);
        var seconds = (double)minutes * 60;
        if (float.IsNaN(minutes) || float.IsInfinity(minutes) || seconds < 0 || seconds > ushort.MaxValue)
            throw new InvalidOperationException("Completion target time must be finite and between 0 and 65535 seconds (18:12:15).");
        return seconds == 0 ? (ushort)0 : checked((ushort)Math.Max(1, Math.Round(seconds, MidpointRounding.AwayFromZero)));
    }

    public void Write(BinaryWriter writer, RaidsCompletionContractDefaults defaults, float bonusRewardFactor)
    {
        for (var partySize = 1; partySize <= 5; ++partySize)
            writer.Write(GetTargetTimeSeconds(defaults.TargetTimeMinutes, partySize));
        writer.Write((ushort)0); // align rewards to four bytes
        writer.Write(TotalBolts.GetValue(defaults.Bolts));
        writer.Write(TotalHeroXp.GetValue(defaults.HeroXp));
        writer.Write(TotalWeaponXp.GetValue(defaults.WeaponXp));
        writer.Write(TotalClassXp.GetValue(defaults.ClassXp));
        writer.Write(bonusRewardFactor);
    }
}
