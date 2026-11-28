#pragma once
#include <QSlider>
#include <QPainter>
#include <QStyle>
#include <QStyleOptionSlider>
#include <algorithm>
#include <cmath>

// The native thumb remains the only interactive value. The live marker is
// a paint-only, theme-aware annotation; it never calls setValue.
class HSLiveSlider : public QSlider {
public:
    HSLiveSlider(double lo,double hi,QWidget *parent=nullptr)
        :QSlider(Qt::Horizontal,parent),low(lo),high(hi)
    {
        setMinimumHeight(std::max(18,sizeHint().height()));
        setToolTip("Saved value (editable)");
    }
    bool hasLiveValue() const {return valid;}
    double liveValue() const {return effective;}
    void setLiveValue(bool present,double value=0)
    {
        present=present&&std::isfinite(value)&&high>low;
        if(valid==present&&(!present||effective==value))return;
        valid=present;
        effective=value;
        const QString tip=valid?QString("Saved value (editable) · Live: %1").arg(value,0,'g',5)
                               :QString("Saved value (editable)");
        if(toolTip()!=tip)setToolTip(tip);
        update();
    }
protected:
    void paintEvent(QPaintEvent *event) override
    {
        QSlider::paintEvent(event);
        if(!valid)return;
        QStyleOptionSlider opt;
        initStyleOption(&opt);
        const auto base=style()->subControlRect(QStyle::CC_Slider,&opt,QStyle::SC_SliderHandle,this);
        const double t=std::clamp((effective-low)/(high-low),0.,1.);
        opt.sliderPosition=minimum()+qRound(t*(maximum()-minimum()));
        opt.sliderValue=opt.sliderPosition;
        const auto live=style()->subControlRect(QStyle::CC_Slider,&opt,QStyle::SC_SliderHandle,this);
        const qreal y=height()-3.5;
        const QPointF a(base.center().x(),y),b(live.center().x(),y);
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        QColor accent=palette().color(QPalette::Highlight);
        QColor line=accent;line.setAlpha(160);
        p.setPen(QPen(line,2,Qt::SolidLine,Qt::RoundCap));
        p.drawLine(a,b);
        p.setPen(QPen(palette().color(QPalette::WindowText),.8));
        p.setBrush(accent);
        p.drawEllipse(b,2.6,2.6);
    }
private:
    double low,high,effective=0;
    bool valid=false;
};
