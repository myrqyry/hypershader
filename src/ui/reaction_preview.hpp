#pragma once
#include <QWidget>
#include <QPainter>
#include <QPalette>
#include <array>
#include <algorithm>

// Read-only calibration meter. Theme colors and geometry are local to
// the dock; this never draws into the OBS program output.
class HSReactionMeter final : public QWidget {
public:
 explicit HSReactionMeter(QWidget*parent=nullptr):QWidget(parent){
  setFixedHeight(24);
  setToolTip("Effective input after sensitivity (0–1 display; higher values shown numerically). Markers: activation, strong, accent.");
 }
 void sample(double value,const std::array<double,3>&edges,bool valid){
  signal=value;thresholds=edges;available=valid;update();
 }
protected:
 void paintEvent(QPaintEvent*)override{
  QPainter p(this);p.setRenderHint(QPainter::Antialiasing);
  const QRectF track(2,4,std::max(1,width()-4),16);
  const auto pal=palette();
  p.setPen(Qt::NoPen);p.setBrush(pal.color(QPalette::Mid));p.drawRoundedRect(track,3,3);
  if(!available)return;
  QRectF fill=track;fill.setWidth(track.width()*std::clamp(signal,0.,1.));
  p.setBrush(pal.color(QPalette::Highlight));p.drawRoundedRect(fill,3,3);
  for(unsigned i=0;i<thresholds.size();i++){
   const double x=track.left()+std::clamp(thresholds[i],0.,1.)*track.width();
   p.setPen(QPen(pal.color(QPalette::Base),3));p.drawLine(QPointF(x,2),QPointF(x,22));
   p.setPen(QPen(pal.color(QPalette::Text),1));p.drawLine(QPointF(x,2),QPointF(x,22));
  }
 }
private:
 bool available=false;double signal=0;
 std::array<double,3> thresholds{};
};
