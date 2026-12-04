module;
#include <vector>
#include <opencv2/core/mat.hpp>

export module Analyze.Histgram;

export namespace ArtifactCore {

class Histogram {
private:
    struct Impl {
        std::vector<std::vector<int>> bins_; // bins_[channel][bin]
        int histSize_ = 256; // Number of bins

        void calculate(const cv::Mat& image);
        std::vector<int> getBins(int channel) const;
        int getMaxValue(int channel) const;
        int getChannelCount() const;
        void normalize();
        void clear();
    };
    Impl* impl_;
public:
    Histogram();
    ~Histogram();

    // Calculate histogram from image
    void calculate(const cv::Mat& image);

    // Get histogram bins for a channel
    std::vector<int> getBins(int channel) const;

    // Get maximum value in a channel
    int getMaxValue(int channel) const;

    // Get number of channels
    int getChannelCount() const;

    // Normalize histogram
    void normalize();

    // Clear histogram
    void clear();
};

// Compatibility alias for the former misspelled public type.
using Histgram = Histogram;

};
