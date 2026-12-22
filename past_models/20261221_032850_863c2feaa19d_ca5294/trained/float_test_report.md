# float_test recognition report

Recordings: **30** | Accuracy: **70.0%**

Results use the highest-score model prediction (top-1). They do not simulate firmware acceptance rules. Model scores are not calibrated probabilities.

No evaluation recordings for: light_on, light_off, red_light, green_light, blue_light, evening_light, music_mode, brightness_high, brightness_mid, white_light, silence, noise. Accuracy covers only represented classes.

## Results by expected command

Recall is the fraction of an expected command's recordings predicted correctly. Precision is the fraction of predictions of a command that were correct. F1 combines precision and recall. Classes without recordings have unmeasured recall/F1; classes never predicted have unmeasured precision.

| Expected command | Recordings | Correct | Recall | Precision | F1 |
| --- | ---: | ---: | ---: | ---: | ---: |
| light_on | 0 | 0 | not measured | not measured | not measured |
| light_off | 0 | 0 | not measured | not measured | not measured |
| red_light | 0 | 0 | not measured | not measured | not measured |
| green_light | 0 | 0 | not measured | not measured | not measured |
| blue_light | 0 | 0 | not measured | not measured | not measured |
| evening_light | 0 | 0 | not measured | not measured | not measured |
| music_mode | 0 | 0 | not measured | not measured | not measured |
| brightness_high | 0 | 0 | not measured | not measured | not measured |
| brightness_low | 20 | 20 | 100.0% | 100.0% | 100.0% |
| brightness_mid | 0 | 0 | not measured | 0.0% | not measured |
| white_light | 0 | 0 | not measured | 0.0% | not measured |
| unknown | 10 | 1 | 10.0% | 100.0% | 18.2% |
| silence | 0 | 0 | not measured | not measured | not measured |
| noise | 0 | 0 | not measured | not measured | not measured |

## What each command was recognized as

Percentages use the number of recordings of the expected command. Only predictions observed in this evaluation are listed.

| Expected command | Predicted command | Count | Share | Result |
| --- | --- | ---: | ---: | --- |
| light_on | no evaluation recordings | 0 | not measured | not measured |
| light_off | no evaluation recordings | 0 | not measured | not measured |
| red_light | no evaluation recordings | 0 | not measured | not measured |
| green_light | no evaluation recordings | 0 | not measured | not measured |
| blue_light | no evaluation recordings | 0 | not measured | not measured |
| evening_light | no evaluation recordings | 0 | not measured | not measured |
| music_mode | no evaluation recordings | 0 | not measured | not measured |
| brightness_high | no evaluation recordings | 0 | not measured | not measured |
| brightness_low | brightness_low | 20 | 100.0% | correct |
| brightness_mid | no evaluation recordings | 0 | not measured | not measured |
| white_light | no evaluation recordings | 0 | not measured | not measured |
| unknown | brightness_mid | 5 | 50.0% | misclassified |
| unknown | white_light | 4 | 40.0% | misclassified |
| unknown | unknown | 1 | 10.0% | correct |
| silence | no evaluation recordings | 0 | not measured | not measured |
| noise | no evaluation recordings | 0 | not measured | not measured |

## Most frequent mistakes

| Expected command | Predicted command | Count | Share of expected command |
| --- | --- | ---: | ---: |
| unknown | brightness_mid | 5 | 50.0% |
| unknown | white_light | 4 | 40.0% |

## Detailed files

- [Complete confusion matrix (rows = expected, columns = predicted)](float_test_confusion.csv)
- [Metrics and prediction counts as JSON](float_test_metrics.json)
- [Per-recording predictions, model scores, speaker and session](float_test_predictions.csv)
