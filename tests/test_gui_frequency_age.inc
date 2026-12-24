void frequency_history_age() {
    using History=gui::legacy_ui::FrequencyHistory;
    using Clock=History::TimePoint;
    const auto start=Clock{}+std::chrono::hours(1);

    // Expiring an older bucket must leave its newer consensus usable.
    History history;
    require(history.add(1.,20,1,1,start+std::chrono::seconds(1))&&
            history.add(2.,20,1,61,start+std::chrono::seconds(61))&&
            history.add(3.,20,1,121,start+std::chrono::seconds(121)),
            "Could not add independent frequency buckets");
    require(history.expire(start+std::chrono::seconds(30)),
            "Old frequency history was not expired");
    auto remaining=history.summarize(10.);
    require(remaining.stable&&remaining.value==2.5,
            "Stale majority remained in the frequency summary");

    // When pruning removes all but the latest bucket, its identity must stay
    // available so a later overlapping fit replaces that same bucket.
    History replacement;
    require(replacement.add(-8.,20,7,1,start+std::chrono::seconds(1))&&
            replacement.add(4.,20,7,61,start+std::chrono::seconds(61))&&
            replacement.expire(start+std::chrono::seconds(30)),
            "Could not retain only the latest frequency bucket");
    require(replacement.add(5.,21,7,62,start+std::chrono::seconds(62)),
            "Latest frequency bucket did not accept its overlapping update");
    const auto latest=replacement.summarize(10.);
    require(latest.stable&&latest.value==5.&&latest.seconds==21&&
            latest.measured==start+std::chrono::seconds(62),
            "Expired history prevented replacement of the latest bucket");

    require(replacement.expire(start+std::chrono::seconds(63)),
            "All expired frequency history was not removed");
    const auto empty=replacement.summarize(10.);
    require(!empty.stable&&!empty.measured&&empty.value==0.&&empty.seconds==0,
            "Empty expired frequency history returned stale summary data");
    require(replacement.add(7.,18,7,62,start+std::chrono::seconds(64)),
            "Fresh observation was rejected after complete expiration");
    const auto fresh=replacement.summarize(10.);
    require(fresh.stable&&fresh.value==7.&&fresh.seconds==18,
            "Fresh post-expiration observation was mixed with stale history");
}
