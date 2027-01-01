package app.organicmaps.wear.library

import android.icu.text.Collator
import android.icu.text.RuleBasedCollator
import android.icu.util.ULocale

/**
 * Names as the app's language orders them, numbers by their value, as localizedStandardCompare on watchOS: "Day 2"
 * before "Day 10". Made once for a whole list.
 */
internal fun nameOrder(): Comparator<Any> =
    (Collator.getInstance(ULocale.getDefault()) as RuleBasedCollator).apply { numericCollation = true }
