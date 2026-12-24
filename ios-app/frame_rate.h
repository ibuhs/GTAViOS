#pragma once

// The frame rate in the settings: 30 by default (the game was made for it), 40 or 60.

#import <UIKit/UIKit.h>

#include <cstddef>
#include <iterator>

namespace gtav {
void SetFrameRate(int fps);  // game_fixes.cpp; 30, 40 or 60, from the next picture on
void ForgetFrameRate();      // before each start of the game
}  // namespace gtav

namespace frame_rate {
inline NSString* const kKey = @"GTAV.FrameRate";
inline constexpr int kRates[] = {30, 40, 60};

inline int Chosen() {
  const int stored = int([NSUserDefaults.standardUserDefaults integerForKey:kKey]);
  return stored == 40 || stored == 60 ? stored : 30;
}

inline void Apply() { gtav::SetFrameRate(Chosen()); }

inline UISegmentedControl* Control() {
  UISegmentedControl* segments = [[UISegmentedControl alloc] initWithItems:@[@"30 FPS", @"40 FPS", @"60 FPS"]];
  const int now = Chosen();
  for (NSUInteger i = 0; i < std::size(kRates); ++i) {
    if (kRates[i] == now) segments.selectedSegmentIndex = NSInteger(i);
  }
  [segments addAction:[UIAction actionWithHandler:^(UIAction* action) {
    const NSInteger index = ((UISegmentedControl*)action.sender).selectedSegmentIndex;
    if (index < 0 || size_t(index) >= std::size(kRates)) return;
    [NSUserDefaults.standardUserDefaults setInteger:kRates[index] forKey:kKey];
    Apply();
  }] forControlEvents:UIControlEventValueChanged];
  return segments;
}

inline UILabel* Help() {
  UILabel* label = [UILabel new];
  label.text = @"Applies at once. The game was made for 30. 40 needs a 120 Hz screen and the Xenalloy renderer; with the original one it stays at 30. 60 is reached only where the phone can manage it. The higher the rate, the warmer the phone.";
  label.font = [UIFont preferredFontForTextStyle:UIFontTextStyleFootnote];
  label.textColor = UIColor.secondaryLabelColor;
  label.numberOfLines = 0;
  return label;
}
}  // namespace frame_rate
