// Animate numbers counting up
function animateValue(element, start, end, duration) {
    const range = end - start;
    const increment = range / (duration / 16);
    let current = start;
    
    const timer = setInterval(() => {
        current += increment;
        if (current >= end) {
            current = end;
            clearInterval(timer);
        }
        element.textContent = Math.floor(current).toLocaleString();
    }, 16);
}

// Initialize dashboard on load
document.addEventListener('DOMContentLoaded', function() {
    // Animate stat values
    const totalUsers = document.getElementById('totalUsers');
    const todayVisits = document.getElementById('todayVisits');
    const totalRevenue = document.getElementById('totalRevenue');
    
    animateValue(totalUsers, 0, 12543, 2000);
    animateValue(todayVisits, 0, 3821, 2000);
    animateValue(totalRevenue, 0, 89420, 2000);
    
    // Draw simple chart
    drawChart();
    
    // Update time every minute
    setInterval(updateActivityTimes, 60000);
    
    // Simulate real-time user count updates every 5 seconds
    setInterval(() => {
        const totalUsers = document.getElementById('totalUsers');
        if (!totalUsers) return;
        const currentValue = parseInt(totalUsers.textContent.replace(/,/g, ''));
        const newValue = currentValue + Math.floor(Math.random() * 5);
        totalUsers.textContent = newValue.toLocaleString();
    }, 5000);
});

// Draw a simple line chart using canvas
function drawChart() {
    const canvas = document.getElementById('visitsChart');
    if (!canvas) return;
    
    const ctx = canvas.getContext('2d');
    const width = canvas.width = canvas.offsetWidth;
    const height = canvas.height = 200;
    
    // Sample data
    const data = [320, 450, 380, 520, 480, 620, 580, 700, 650, 820, 780, 950];
    const labels = ['1月', '2月', '3月', '4月', '5月', '6月', '7月', '8月', '9月', '10月', '11月', '12月'];
    
    const padding = 40;
    const chartWidth = width - padding * 2;
    const chartHeight = height - padding * 2;
    
    const max = Math.max(...data);
    const stepX = chartWidth / (data.length - 1);
    const stepY = chartHeight / max;
    
    // Clear canvas
    ctx.clearRect(0, 0, width, height);
    
    // Draw grid lines
    ctx.strokeStyle = '#e5e7eb';
    ctx.lineWidth = 1;
    for (let i = 0; i <= 5; i++) {
        const y = padding + (chartHeight / 5) * i;
        ctx.beginPath();
        ctx.moveTo(padding, y);
        ctx.lineTo(width - padding, y);
        ctx.stroke();
    }
    
    // Draw line
    ctx.strokeStyle = '#3b82f6';
    ctx.lineWidth = 3;
    ctx.lineJoin = 'round';
    ctx.lineCap = 'round';
    
    ctx.beginPath();
    data.forEach((value, index) => {
        const x = padding + index * stepX;
        const y = height - padding - value * stepY;
        
        if (index === 0) {
            ctx.moveTo(x, y);
        } else {
            ctx.lineTo(x, y);
        }
    });
    ctx.stroke();
    
    // Draw area under line
    ctx.lineTo(width - padding, height - padding);
    ctx.lineTo(padding, height - padding);
    ctx.closePath();
    ctx.fillStyle = 'rgba(59, 130, 246, 0.1)';
    ctx.fill();
    
    // Draw points
    ctx.fillStyle = '#3b82f6';
    data.forEach((value, index) => {
        const x = padding + index * stepX;
        const y = height - padding - value * stepY;
        
        ctx.beginPath();
        ctx.arc(x, y, 4, 0, Math.PI * 2);
        ctx.fill();
    });
    
    // Draw labels
    ctx.fillStyle = '#6b7280';
    ctx.font = '12px sans-serif';
    ctx.textAlign = 'center';
    
    labels.forEach((label, index) => {
        if (index % 2 === 0) { // Show every other label to avoid crowding
            const x = padding + index * stepX;
            ctx.fillText(label, x, height - 10);
        }
    });
}

// Update activity times (simulated)
function updateActivityTimes() {
    const activityList = document.getElementById('activityList');
    if (!activityList) return;
    
    // Initial activity times in minutes: [new user registration, payment, system update]
    const INITIAL_ACTIVITY_TIMES = [2, 5, 60];
    
    const items = activityList.querySelectorAll('.activity-time');
    items.forEach((item, index) => {
        const minutes = INITIAL_ACTIVITY_TIMES[index] + 1;
        if (minutes < 60) {
            item.textContent = `${minutes}分钟前`;
        } else {
            item.textContent = `${Math.floor(minutes / 60)}小时前`;
        }
    });
}
