# float_validation recognition report

Recordings: **140** | Accuracy: **92.9%**

Results use the highest-score model prediction (top-1). They do not simulate firmware acceptance rules. Model scores are not calibrated probabilities.

## Results by expected command

Recall is the fraction of an expected command's recordings predicted correctly. Precision is the fraction of predictions of a command that were correct. F1 combines precision and recall. Classes without recordings have unmeasured recall/F1; classes never predicted have unmeasured precision.

| Expected command | Recordings | Correct | Recall | Precision | F1 |
| --- | ---: | ---: | ---: | ---: | ---: |
| light_on | 10 | 9 | 90.0% | 100.0% | 94.7% |
| light_off | 10 | 10 | 100.0% | 100.0% | 100.0% |
| red_light | 10 | 9 | 90.0% | 100.0% | 94.7% |
| green_light | 10 | 10 | 100.0% | 100.0% | 100.0% |
| blue_light | 10 | 10 | 100.0% | 100.0% | 100.0% |
| evening_light | 10 | 10 | 100.0% | 100.0% | 100.0% |
| music_mode | 10 | 10 | 100.0% | 100.0% | 100.0% |
| brightness_high | 10 | 10 | 100.0% | 90.9% | 95.2% |
| brightness_low | 10 | 10 | 100.0% | 100.0% | 100.0% |
| brightness_mid | 10 | 10 | 100.0% | 100.0% | 100.0% |
| white_light | 10 | 10 | 100.0% | 100.0% | 100.0% |
| unknown | 10 | 10 | 100.0% | 62.5% | 76.9% |
| silence | 10 | 10 | 100.0% | 76.9% | 87.0% |
| noise | 10 | 2 | 20.0% | 100.0% | 33.3% |

## What each command was recognized as

Percentages use the number of recordings of the expected command. Only predictions observed in this evaluation are listed.

| Expected command | Predicted command | Count | Share | Result |
| --- | --- | ---: | ---: | --- |
| light_on | light_on | 9 | 90.0% | correct |
| light_on | brightness_high | 1 | 10.0% | misclassified |
| light_off | light_off | 10 | 100.0% | correct |
| red_light | red_light | 9 | 90.0% | correct |
| red_light | unknown | 1 | 10.0% | misclassified |
| green_light | green_light | 10 | 100.0% | correct |
| blue_light | blue_light | 10 | 100.0% | correct |
| evening_light | evening_light | 10 | 100.0% | correct |
| music_mode | music_mode | 10 | 100.0% | correct |
| brightness_high | brightness_high | 10 | 100.0% | correct |
| brightness_low | brightness_low | 10 | 100.0% | correct |
| brightness_mid | brightness_mid | 10 | 100.0% | correct |
| white_light | white_light | 10 | 100.0% | correct |
| unknown | unknown | 10 | 100.0% | correct |
| silence | silence | 10 | 100.0% | correct |
| noise | unknown | 5 | 50.0% | misclassified |
| noise | silence | 3 | 30.0% | misclassified |
| noise | noise | 2 | 20.0% | correct |

## Most frequent mistakes

| Expected command | Predicted command | Count | Share of expected command |
| --- | --- | ---: | ---: |
| noise | unknown | 5 | 50.0% |
| noise | silence | 3 | 30.0% |
| light_on | brightness_high | 1 | 10.0% |
| red_light | unknown | 1 | 10.0% |

## Detailed files

- [Complete confusion matrix (rows = expected, columns = predicted)](float_validation_confusion.csv)
- [Metrics and prediction counts as JSON](float_validation_metrics.json)
- [Per-recording predictions, model scores, speaker and session](float_validation_predictions.csv)
